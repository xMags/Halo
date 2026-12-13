#include "FakeTransport.h"
#include "TestHttpSource.h"
#include "net/NetworkTransport.h"
#include "subtitles/VideoHash.h"
#include "vectors.h"

#include <QFile>
#include <QJsonArray>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTest>

using namespace halo::core;
using halo::testing::FakeTransport;
using Qt::Literals::StringLiterals::operator""_s;

namespace {

const QString kPlayLink = u"https://addon.example/playback/abc"_s;
const QUrl kFileUrl(u"https://cdn.example/dld/1"_s);

QByteArray chunk(const QJsonObject& spec) {
    if (spec.value(u"pattern"_s).toString() == u"mod251"_s) {
        const qint64 from = static_cast<qint64>(spec.value(u"from"_s).toDouble());
        QByteArray bytes(spec.value(u"length"_s).toInt(), 0);
        for (qsizetype index = 0; index < bytes.size(); ++index) {
            bytes[index] = static_cast<char>((from + index) % 251);
        }
        return bytes;
    }
    return QByteArray::fromHex(spec.value(u"hex"_s).toString().toLatin1());
}

/// A file of `size` bytes whose byte i is i % 251, served the way a debrid
/// play link is: the play link redirects to the file's own URL.
FakeTransport::Responder server(qint64 size) {
    return [size](const HttpRequest& request) -> Result<HttpResponse> {
        HttpResponse response;
        // Like ElfHosted: a HEAD on a good link goes to the placeholder clip.
        if (request.method == "HEAD") {
            response.status = 200;
            response.finalUrl = QUrl(u"https://slate.elfhosted.com/cache/x/playlist.m3u8"_s);
            return response;
        }
        QByteArray range;
        for (const auto& [key, value] : request.headers) {
            if (key == "Range") {
                range = value;
            }
        }
        const QRegularExpression pattern(u"^bytes=(\\d+)-(\\d+)$"_s);
        const auto match = pattern.match(QString::fromLatin1(range));
        response.finalUrl = kFileUrl;
        if (!match.hasMatch()) {
            response.status = 200;
            response.body = "whole file";
            return response;
        }
        const qint64 from = match.captured(1).toLongLong();
        const qint64 to = std::min<qint64>(match.captured(2).toLongLong(), size - 1);
        response.status = 206;
        response.headers.append({QByteArrayLiteral("content-range"),
                                 u"bytes %1-%2/%3"_s.arg(from).arg(to).arg(size).toLatin1()});
        for (qint64 at = from; at <= to; ++at) {
            response.body.append(static_cast<char>(at % 251));
        }
        return response;
    };
}

template <typename T, typename Start>
Result<T> run(Start start) {
    std::optional<Result<T>> result;
    start([&result](Result<T> answer) { result.emplace(std::move(answer)); });
    static_cast<void>(QTest::qWaitFor([&result] { return result.has_value(); }, 5000));
    return std::move(result).value();
}

}  // namespace

class VideoHashTest : public QObject {
    Q_OBJECT

private slots:
    void theHashOfChunksFollowsTheVectors() {
        const QJsonArray rows =
            halo::testing::loadVectors(u"video-hash.json"_s).value(u"cases"_s).toArray();
        QVERIFY(rows.size() >= 8);
        for (const QJsonValue& row : rows) {
            const QJsonObject entry = row.toObject();
            const VideoHash hash = computeVideoHashFromChunks(
                static_cast<qint64>(entry.value(u"size"_s).toDouble()),
                chunk(entry.value(u"head"_s).toObject()), chunk(entry.value(u"tail"_s).toObject()));
            QVERIFY2(hash.hash == entry.value(u"hash"_s).toString(),
                     qPrintable(entry.value(u"name"_s).toString()));
        }
    }

    void aFileOnDiskHashesAsItsLinkWould() {
        const qint64 size = 3 * kVideoHashChunkBytes + 17;
        QByteArray bytes;
        for (qint64 at = 0; at < size; ++at) {
            bytes.append(static_cast<char>(at % 251));
        }
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(u"video.mkv"_s);
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(bytes), size);
        file.close();

        const auto local = computeVideoHashOfFile(path);
        QVERIFY(local.has_value());
        QCOMPARE(*local, computeVideoHashFromChunks(size, bytes.first(kVideoHashChunkBytes),
                                                    bytes.last(kVideoHashChunkBytes)));
        // The same file behind a link gives the same hash.
        FakeTransport transport;
        transport.fallback = server(size);
        const auto remote = run<VideoHash>(
            [&](auto reply) { static_cast<void>(computeVideoHash(transport, kPlayLink, reply)); });
        QVERIFY(remote.has_value());
        QCOMPARE(*local, *remote);

        QVERIFY(!computeVideoHashOfFile(dir.filePath(u"missing.mkv"_s)).has_value());
        QFile small(dir.filePath(u"small.mkv"_s));
        QVERIFY(small.open(QIODevice::WriteOnly));
        small.write(bytes.first(kVideoHashChunkBytes));
        small.close();
        QVERIFY(!computeVideoHashOfFile(small.fileName()).has_value());
    }

    void theSizeComesFromARangedGetNeverAHead() {
        const qint64 size = 3 * kVideoHashChunkBytes + 17;
        FakeTransport transport;
        transport.fallback = server(size);
        const auto result = run<VideoHash>(
            [&](auto reply) { static_cast<void>(computeVideoHash(transport, kPlayLink, reply)); });
        QVERIFY(result.has_value());

        QByteArray head;
        QByteArray tail;
        for (qint64 at = 0; at < kVideoHashChunkBytes; ++at) {
            head.append(static_cast<char>(at % 251));
        }
        for (qint64 at = size - kVideoHashChunkBytes; at < size; ++at) {
            tail.append(static_cast<char>(at % 251));
        }
        QCOMPARE(*result, computeVideoHashFromChunks(size, head, tail));
        for (const HttpRequest& request : transport.requests) {
            QVERIFY(request.method != "HEAD");
        }
    }

    void theChunksAreReadFromWhereThePlayLinkLed() {
        FakeTransport transport;
        transport.fallback = server(4 * kVideoHashChunkBytes);
        QVERIFY(run<VideoHash>([&](auto reply) {
                    static_cast<void>(computeVideoHash(transport, kPlayLink, reply));
                }).has_value());
        QCOMPARE(transport.requests.size(), size_t{3});
        QCOMPARE(transport.requests[0].url.toString(), kPlayLink);
        // The play link resolved once: both chunks come from the file itself.
        QCOMPARE(transport.requests[1].url, kFileUrl);
        QCOMPARE(transport.requests[2].url, kFileUrl);
        // The first request only asks for the size, so it needs no body.
        QVERIFY(transport.requests[0].headersOnly);
        // The chunk reads refuse a host that sends the whole file.
        QCOMPARE(transport.requests[1].maxBodyBytes, kVideoHashChunkBytes);
    }

    void theStreamsHeadersGoWithEveryRequestOnItsOwnHostOnly() {
        const QList<QPair<QByteArray, QByteArray>> headers{{"X-Halo-Check", "yes"}};
        const auto hasHeader = [](const HttpRequest& request) {
            for (const auto& [key, value] : request.headers) {
                if (key == "X-Halo-Check") {
                    return true;
                }
            }
            return false;
        };
        // The play link leads to another host: only the first request carries them.
        FakeTransport away;
        away.fallback = server(4 * kVideoHashChunkBytes);
        QVERIFY(run<VideoHash>([&](auto reply) {
                    static_cast<void>(computeVideoHash(away, kPlayLink, reply, headers));
                }).has_value());
        QCOMPARE(away.requests.size(), size_t{3});
        QVERIFY(hasHeader(away.requests[0]));
        QVERIFY(!hasHeader(away.requests[1]));
        QVERIFY(!hasHeader(away.requests[2]));

        // The file is on the same host: all three carry them.
        FakeTransport home;
        const FakeTransport::Responder inner = server(4 * kVideoHashChunkBytes);
        home.fallback = [inner](const HttpRequest& request) -> Result<HttpResponse> {
            Result<HttpResponse> response = inner(request);
            if (response.has_value()) {
                response->finalUrl = QUrl(request.url.toString() + u"/file.mkv"_s);
            }
            return response;
        };
        QVERIFY(run<VideoHash>([&](auto reply) {
                    static_cast<void>(computeVideoHash(home, kPlayLink, reply, headers));
                }).has_value());
        QCOMPARE(home.requests.size(), size_t{3});
        for (const HttpRequest& request : home.requests) {
            QVERIFY(hasHeader(request));
        }
    }

    // Over the app's real transport: a debrid play link answers with a
    // redirect to the file on the CDN's own host.
    void aPlayLinkThatRedirectsToAnotherHostIsHashedThere() {
        halo::testing::TestHttpSource link;
        halo::testing::TestHttpSource cdn;
        QVERIFY(link.listen() && cdn.listen());
        cdn.body.resize(4 * kVideoHashChunkBytes);
        for (qsizetype index = 0; index < cdn.body.size(); ++index) {
            cdn.body[index] = static_cast<char>(index % 251);
        }
        link.redirectPath = "/play";
        link.redirectTo = cdn.url(u"/file.mkv"_s).toUtf8();
        NetworkTransport transport;
        const QList<QPair<QByteArray, QByteArray>> headers{{"X-Halo-Check", "yes"}};
        const auto hashed = run<VideoHash>([&](auto reply) {
            static_cast<void>(computeVideoHash(transport, link.url(u"/play"_s), reply, headers));
        });
        QVERIFY2(hashed.has_value(), qPrintable(hashed ? QString() : hashed.error().message));
        const VideoHash expected = computeVideoHashFromChunks(
            cdn.body.size(), QByteArrayView(cdn.body).first(kVideoHashChunkBytes),
            QByteArrayView(cdn.body).last(kVideoHashChunkBytes));
        QCOMPARE(hashed->hash, expected.hash);
        // The stream's headers went to the play link's host only.
        QCOMPARE(link.seen.front().headers.value("x-halo-check"), QByteArray("yes"));
        for (const auto& seen : cdn.seen) {
            QVERIFY(!seen.headers.contains("x-halo-check"));
        }
    }

    void aHostThatIgnoresRangesGivesNoHash() {
        FakeTransport transport;
        transport.fallback = [](const HttpRequest&) -> Result<HttpResponse> {
            HttpResponse response;
            response.status = 200;
            response.finalUrl = kFileUrl;
            response.body = "whole file";
            return response;
        };
        const auto result = run<VideoHash>(
            [&](auto reply) { static_cast<void>(computeVideoHash(transport, kPlayLink, reply)); });
        QVERIFY(!result.has_value());
        QCOMPARE(result.error().kind, ErrorKind::InvalidResponse);
    }

    void aHostThatAnswersTheChunksWithTheWholeFileGivesNoHash() {
        FakeTransport transport;
        const FakeTransport::Responder good = server(4 * kVideoHashChunkBytes);
        transport.fallback = [good](const HttpRequest& request) -> Result<HttpResponse> {
            // The size probe is honoured, the chunk reads are not.
            if (request.headers.last().second == "bytes=0-0") {
                return good(request);
            }
            HttpResponse response;
            response.status = 200;
            response.finalUrl = kFileUrl;
            return response;
        };
        const auto result = run<VideoHash>(
            [&](auto reply) { static_cast<void>(computeVideoHash(transport, kPlayLink, reply)); });
        QVERIFY(!result.has_value());
        QCOMPARE(result.error().kind, ErrorKind::InvalidResponse);
    }

    void aFileSmallerThanTwoChunksGivesNoHash() {
        FakeTransport transport;
        transport.fallback = server(2 * kVideoHashChunkBytes - 1);
        const auto result = run<VideoHash>(
            [&](auto reply) { static_cast<void>(computeVideoHash(transport, kPlayLink, reply)); });
        QVERIFY(!result.has_value());
        QCOMPARE(result.error().kind, ErrorKind::Unsupported);
    }

    void aNetworkFailureIsReported() {
        FakeTransport transport;
        transport.queue.push_back(FakeTransport::networkFailure());
        const auto result = run<VideoHash>(
            [&](auto reply) { static_cast<void>(computeVideoHash(transport, kPlayLink, reply)); });
        QCOMPARE(result.error().kind, ErrorKind::Network);
    }
};

QTEST_GUILESS_MAIN(VideoHashTest)
#include "tst_video_hash.moc"
