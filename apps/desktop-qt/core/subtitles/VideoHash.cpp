#include "subtitles/VideoHash.h"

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

HttpRequest ranged(const QUrl& url, qint64 first, qint64 last) {
    HttpRequest request;
    request.method = "GET";
    request.url = url;
    request.headers.append(
        {QByteArrayLiteral("Range"), u"bytes=%1-%2"_s.arg(first).arg(last).toLatin1()});
    return request;
}

/// The two chunk reads of one hash, after the size is known.
class ChunkReads final : public HttpCall, public std::enable_shared_from_this<ChunkReads> {
public:
    ChunkReads(HttpTransport& transport, QUrl url, qint64 size, Reply<VideoHash> reply)
        : transport_(transport), url_(std::move(url)), size_(size), reply_(std::move(reply)) {}

    void start() {
        const auto read = [this](qint64 first, qint64 last, QByteArray& into,
                                 std::shared_ptr<HttpCall>& call) {
            HttpRequest request = ranged(url_, first, last);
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
    HashCall(HttpTransport& transport, QString url, Reply<VideoHash> reply)
        : transport_(transport), url_(std::move(url)), reply_(std::move(reply)) {}

    void start() {
        HttpRequest probe = ranged(QUrl(url_), 0, 0);
        probe.headersOnly = true;
        probeCall_ = transport_.send(std::move(probe),
                                     [self = shared_from_this()](Result<HttpResponse> answer) {
                                         self->probed(std::move(answer));
                                     });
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
    void probed(Result<HttpResponse> answer) {
        if (cancelled_) {
            reply_(std::unexpected(Error{ErrorKind::Cancelled, u"cancelled"_s}));
            return;
        }
        if (!answer) {
            reply_(std::unexpected(std::move(answer.error())));
            return;
        }
        // "bytes 0-0/123456"
        static const QRegularExpression digits(u"^\\d+$"_s);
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
        const QUrl source = answer->finalUrl.isEmpty() ? QUrl(url_) : answer->finalUrl;
        chunks_ = std::make_shared<ChunkReads>(transport_, source, size, std::move(reply_));
        chunks_->start();
    }

    HttpTransport& transport_;
    QString url_;
    Reply<VideoHash> reply_;
    std::shared_ptr<HttpCall> probeCall_;
    std::shared_ptr<ChunkReads> chunks_;
    bool cancelled_ = false;
};

}  // namespace

VideoHash computeVideoHashFromChunks(qint64 size, QByteArrayView head, QByteArrayView tail) {
    const std::uint64_t hash = static_cast<std::uint64_t>(size) + sumWords(head) + sumWords(tail);
    return {QStringLiteral("%1").arg(hash, 16, 16, QLatin1Char('0')), size};
}

Call computeVideoHash(HttpTransport& transport, const QString& url, Reply<VideoHash> reply) {
    auto call = std::make_shared<HashCall>(transport, url, std::move(reply));
    call->start();
    return call;
}

}  // namespace halo::core
