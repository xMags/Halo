#include "subtitles/VideoHash.h"

#include "downloads/Redirect.h"

#include <QFile>
#include <QRegularExpression>

#include <array>
#include <cstdint>
#include <memory>
#include <utility>

namespace halo::core {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

/// The words of a chunk summed modulo 2^64; unsigned arithmetic wraps.
std::uint64_t sumWords(QByteArrayView chunk) {
    std::uint64_t sum = 0;
    const qsizetype whole = chunk.size() - chunk.size() % 8;
    for (qsizetype offset = 0; offset < whole; offset += 8) {
        std::uint64_t word = 0;
        for (int byte = 7; byte >= 0; --byte) {
            word = (word << 8) | static_cast<std::uint8_t>(chunk[offset + byte]);
        }
        sum += word;
    }
    // Trailing bytes (a chunk that is not a multiple of 8) count as one
    // zero-padded word.
    if (whole < chunk.size()) {
        std::uint64_t word = 0;
        for (qsizetype index = chunk.size() - 1; index >= whole; --index) {
            word = (word << 8) | static_cast<std::uint8_t>(chunk[index]);
        }
        sum += word;
    }
    return sum;
}

using Headers = QList<QPair<QByteArray, QByteArray>>;

HttpRequest ranged(const QUrl& url, qint64 first, qint64 last, const Headers& extra) {
    HttpRequest request;
    request.method = "GET";
    request.url = url;
    // The stream's own headers first; the Range below is this request's own.
    request.headers = extra;
    request.headers.append(
        {QByteArrayLiteral("Range"), u"bytes=%1-%2"_s.arg(first).arg(last).toLatin1()});
    return request;
}

/// The two chunk reads of one hash, after the size is known.
class ChunkReads final : public HttpCall, public std::enable_shared_from_this<ChunkReads> {
public:
    ChunkReads(HttpTransport& transport, QUrl url, qint64 size, Reply<VideoHash> reply,
               Headers headers)
        : transport_(transport),
          url_(std::move(url)),
          size_(size),
          reply_(std::move(reply)),
          headers_(std::move(headers)) {}

    void start() {
        const auto read = [this](qint64 first, qint64 last, QByteArray& into,
                                 std::shared_ptr<HttpCall>& call) {
            HttpRequest request = ranged(url_, first, last, headers_);
            // A host that ignores Range sends the whole file: refuse it
            // rather than downloading gigabytes for a hash.
            request.maxBodyBytes = kVideoHashChunkBytes;
            call = transport_.send(std::move(request),
                                   [self = shared_from_this(), &into](Result<HttpResponse> answer) {
                                       self->answered(into, std::move(answer));
                                   });
        };
        read(0, kVideoHashChunkBytes - 1, head_, headCall_);
        read(size_ - kVideoHashChunkBytes, size_ - 1, tail_, tailCall_);
    }

    void cancel() override {
        for (const auto& call : {headCall_, tailCall_}) {
            if (call != nullptr) {
                call->cancel();
            }
        }
    }

private:
    void answered(QByteArray& into, Result<HttpResponse> answer) {
        if (failed_) {
            return;
        }
        if (!answer) {
            fail(std::move(answer.error()));
            return;
        }
        // 200 means the host ignored Range and is sending the whole file.
        if (answer->status != 206) {
            fail(
                Error{ErrorKind::InvalidResponse,
                      u"Range not supported (%1) for %2"_s.arg(answer->status).arg(url_.toString()),
                      answer->status});
            return;
        }
        into = std::move(answer->body);
        if (++arrived_ == 2) {
            reply_(computeVideoHashFromChunks(size_, head_, tail_));
        }
    }

    void fail(Error error) {
        failed_ = true;
        cancel();
        reply_(std::unexpected(std::move(error)));
    }

    HttpTransport& transport_;
    QUrl url_;
    qint64 size_;
    Reply<VideoHash> reply_;
    Headers headers_;
    QByteArray head_;
    QByteArray tail_;
    std::shared_ptr<HttpCall> headCall_;
    std::shared_ptr<HttpCall> tailCall_;
    int arrived_ = 0;
    bool failed_ = false;
};

/// The size probe and, after it, the chunk reads.
class HashCall final : public HttpCall, public std::enable_shared_from_this<HashCall> {
public:
    HashCall(HttpTransport& transport, QString url, Reply<VideoHash> reply, Headers headers)
        : transport_(transport),
          url_(std::move(url)),
          reply_(std::move(reply)),
          headers_(std::move(headers)) {}

    void start() {
        current_ = QUrl(url_);
        sendProbe();
    }

    void cancel() override {
        cancelled_ = true;
        if (probeCall_ != nullptr) {
            probeCall_->cancel();
        }
        if (chunks_ != nullptr) {
            chunks_->cancel();
        }
    }

private:
    /// The stream's headers, until a hop has left the play link's origin.
    [[nodiscard]] Headers carried() const { return crossedOrigin_ ? Headers{} : headers_; }

    /// Asks for the first byte. Redirects are followed here, hop by hop: a
    /// debrid play link sends the player to the file on its CDN's own host,
    /// and the stream's headers must not go along to it.
    void sendProbe() {
        HttpRequest probe = ranged(current_, 0, 0, carried());
        probe.headersOnly = true;
        probe.followRedirects = false;
        probeCall_ = transport_.send(std::move(probe),
                                     [self = shared_from_this()](Result<HttpResponse> answer) {
                                         self->probed(std::move(answer));
                                     });
    }

    void probed(Result<HttpResponse> answer) {
        if (cancelled_) {
            reply_(std::unexpected(Error{ErrorKind::Cancelled, u"cancelled"_s}));
            return;
        }
        if (!answer) {
            reply_(std::unexpected(std::move(answer.error())));
            return;
        }
        if (downloads::isRedirectStatus(answer->status)) {
            const auto target = downloads::nextRedirectTarget(
                current_, QString::fromLatin1(answer->header("location")), hops_);
            if (!target) {
                reply_(std::unexpected(
                    Error{ErrorKind::InvalidResponse,
                          u"Cannot follow the redirect from %1"_s.arg(current_.toString()),
                          answer->status}));
                return;
            }
            crossedOrigin_ = crossedOrigin_ || !target->sameOrigin;
            current_ = target->url;
            ++hops_;
            sendProbe();
            return;
        }
        // "bytes 0-0/123456"
        static const QRegularExpression digits(u"^\\d+\\z"_s);
        const QString total =
            QString::fromLatin1(answer->header("content-range")).section(u'/', 1, 1).trimmed();
        if (answer->status != 206 || !digits.match(total).hasMatch()) {
            reply_(std::unexpected(
                Error{ErrorKind::InvalidResponse,
                      u"Cannot determine file size for %1 (%2)"_s.arg(url_).arg(answer->status),
                      answer->status}));
            return;
        }
        const qint64 size = total.toLongLong();
        if (size < 2 * kVideoHashChunkBytes) {
            reply_(std::unexpected(
                Error{ErrorKind::Unsupported, u"File too small to hash (%1 bytes)"_s.arg(size)}));
            return;
        }
        // A transport that followed a redirect itself names where it ended.
        const QUrl source = answer->finalUrl.isEmpty() ? current_ : answer->finalUrl;
        // The stream's headers stay with the host they were meant for: a
        // redirect to another origin gets none of them.
        const QUrl first(url_);
        const bool sameOrigin = !crossedOrigin_ && source.scheme() == first.scheme() &&
                                source.host() == first.host() && source.port() == first.port();
        chunks_ = std::make_shared<ChunkReads>(transport_, source, size, std::move(reply_),
                                               sameOrigin ? headers_ : Headers{});
        chunks_->start();
    }

    HttpTransport& transport_;
    QString url_;
    Reply<VideoHash> reply_;
    Headers headers_;
    std::shared_ptr<HttpCall> probeCall_;
    std::shared_ptr<ChunkReads> chunks_;
    bool cancelled_ = false;
    /// Where the probe is asking now.
    QUrl current_;
    int hops_ = 0;
    bool crossedOrigin_ = false;
};

}  // namespace

VideoHash computeVideoHashFromChunks(qint64 size, QByteArrayView head, QByteArrayView tail) {
    const std::uint64_t hash = static_cast<std::uint64_t>(size) + sumWords(head) + sumWords(tail);
    return {QStringLiteral("%1").arg(hash, 16, 16, QLatin1Char('0')), size};
}

std::optional<VideoHash> computeVideoHashOfFile(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return std::nullopt;
    }
    const qint64 size = file.size();
    if (size < 2 * kVideoHashChunkBytes) {
        return std::nullopt;
    }
    const QByteArray head = file.read(kVideoHashChunkBytes);
    if (head.size() != kVideoHashChunkBytes || !file.seek(size - kVideoHashChunkBytes)) {
        return std::nullopt;
    }
    const QByteArray tail = file.read(kVideoHashChunkBytes);
    if (tail.size() != kVideoHashChunkBytes) {
        return std::nullopt;
    }
    return computeVideoHashFromChunks(size, head, tail);
}

Call computeVideoHash(HttpTransport& transport, const QString& url, Reply<VideoHash> reply,
                      QList<QPair<QByteArray, QByteArray>> headers) {
    auto call = std::make_shared<HashCall>(transport, url, std::move(reply), std::move(headers));
    call->start();
    return call;
}

}  // namespace halo::core
