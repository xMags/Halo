#include "discord/IpcTransport.h"
#include "discord/PresenceService.h"

#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QTest>

using namespace halo::core::discord;
using Qt::Literals::StringLiterals::operator""_s;

namespace {

/// Records what reached "Discord"; can be told to fail the next sends, and
/// answers on the event loop, as a real transport does.
class FakeTransport final : public PresenceTransport {
public:
    QStringList applicationIds;
    QStringList payloads;
    int failuresRemaining = 0;

    void send(const QString& applicationId, const QString& payload,
              std::function<void(bool)> done) override {
        applicationIds.append(applicationId);
        payloads.append(payload);
        const bool ok = failuresRemaining == 0;
        if (!ok) {
            --failuresRemaining;
        }
        QMetaObject::invokeMethod(
            QCoreApplication::instance(), [done = std::move(done), ok] { done(ok); },
            Qt::QueuedConnection);
    }
};

PlaybackSnapshot playing(quint64 seek = 1, double position = 120.0) {
    PlaybackSnapshot state;
    state.fileSerial = 7;
    state.seekSerial = seek;
    state.positionSeconds = position;
    state.durationSeconds = 3600.0;
    return state;
}

PresenceMedia arrival() {
    return {u"Arrival"_s, {}, {}, u"movie"_s, {}};
}

/// A stand-in Discord: answers the handshake with READY, and each command
/// with a success, or with ERROR for the first `refusals` commands.
class FakeDiscord final : public QObject {
public:
    explicit FakeDiscord(const QString& name) {
        QLocalServer::removeServer(name);
        QVERIFY(server_.listen(name));
        connect(&server_, &QLocalServer::newConnection, this, [this] {
            QLocalSocket* const socket = server_.nextPendingConnection();
            connect(socket, &QLocalSocket::readyRead, this, [this, socket] { read(socket); });
        });
    }

    int refusals = 0;
    QStringList commands;
    bool pingFirst = true;

private:
    void read(QLocalSocket* socket) {
        buffer_.append(socket->readAll());
        while (buffer_.size() >= 8) {
            const quint32 opcode = static_cast<quint8>(buffer_.at(0));
            quint32 length = 0;
            for (int index = 3; index >= 0; --index) {
                length = (length << 8) | static_cast<quint8>(buffer_.at(4 + index));
            }
            if (buffer_.size() < 8 + static_cast<qsizetype>(length)) {
                return;
            }
            const QByteArray payload = buffer_.mid(8, static_cast<qsizetype>(length));
            buffer_.remove(0, 8 + static_cast<qsizetype>(length));
            if (opcode == 0) {
                reply(socket, QByteArrayLiteral("{\"cmd\":\"DISPATCH\",\"evt\":\"READY\"}"), true);
            } else if (opcode == 1) {
                commands.append(QString::fromUtf8(payload));
                if (refusals > 0) {
                    --refusals;
                    reply(socket, QByteArrayLiteral("{\"evt\":\"ERROR\"}"), false);
                } else {
                    reply(socket, QByteArrayLiteral("{\"evt\":null}"), false);
                }
            }
        }
    }

    void reply(QLocalSocket* socket, const QByteArray& body, bool withPing) {
        const auto frame = [](quint32 opcode, const QByteArray& payload) {
            QByteArray bytes;
            for (const quint32 value : {opcode, static_cast<quint32>(payload.size())}) {
                for (int index = 0; index < 4; ++index) {
                    bytes.append(static_cast<char>((value >> (8 * index)) & 0xFF));
                }
            }
            return bytes + payload;
        };
        // A ping first, which the client must answer before the real reply.
        if (withPing && pingFirst) {
            socket->write(frame(3, QByteArrayLiteral("{}")));
        }
        socket->write(frame(1, body));
    }

    QLocalServer server_;
    QByteArray buffer_;
};

}  // namespace

class DiscordServiceTest : public QObject {
    Q_OBJECT

private slots:
    void aPlayingActivityIsSentOnceAndNotAgainUntilTheRefresh() {
        FakeTransport transport;
        PresenceService service(true, transport, 10);
        service.setMedia(arrival());
        service.update(playing(), 1000);
        QTRY_COMPARE(transport.payloads.size(), 1);
        QCOMPARE(transport.applicationIds.first(), QString::fromLatin1(kApplicationId));
        service.update(playing(1, 125.0), 1005);
        QTest::qWait(30);
        QCOMPARE(transport.payloads.size(), 1);
        // Fifteen seconds on, the same activity is sent again to re-anchor the timer.
        service.update(playing(1, 135.0), 1016);
        QTRY_COMPARE(transport.payloads.size(), 2);
    }

    void aFailedDeliveryIsTriedAgainAndANewerCommandReplacesIt() {
        FakeTransport transport;
        transport.failuresRemaining = 1;
        PresenceService service(true, transport, 10);
        service.setMedia(arrival());
        service.update(playing(), 1000);
        QTRY_COMPARE(transport.payloads.size(), 2);
        QCOMPARE(transport.payloads.at(0).contains(u"Arrival"_s), true);

        FakeTransport second;
        second.failuresRemaining = 1;
        PresenceService again(true, second, 50);
        again.setMedia(arrival());
        again.update(playing(1, 10.0), 1000);
        QTRY_COMPARE(second.payloads.size(), 1);
        // While the retry waits, a seek arrives: that is what goes next.
        again.update(playing(2, 900.0), 1002);
        QTRY_COMPARE(second.payloads.size(), 2);
        QVERIFY(second.payloads.last().contains(u"\"start\":%1"_s.arg(1002 - 900)));
    }

    void turningItOffClearsAndOnReplaysTheLastActivity() {
        FakeTransport transport;
        PresenceService service(true, transport, 10);
        service.setMedia(arrival());
        service.update(playing(), 1000);
        QTRY_COMPARE(transport.payloads.size(), 1);
        service.setEnabled(false);
        QTRY_COMPARE(transport.payloads.size(), 2);
        QVERIFY(transport.payloads.last().contains(u"\"activity\":null"_s));
        service.update(playing(1, 130.0), 1010);
        service.setEnabled(true);
        QTRY_COMPARE(transport.payloads.size(), 3);
        QVERIFY(transport.payloads.last().contains(u"Arrival"_s));
    }

    void whenPlaybackEndsDiscordIsCleared() {
        FakeTransport transport;
        PresenceService service(true, transport, 10);
        service.setMedia(arrival());
        service.update(playing(), 1000);
        QTRY_COMPARE(transport.payloads.size(), 1);
        PlaybackSnapshot ended = playing();
        ended.ended = true;
        service.update(ended, 1001);
        QTRY_COMPARE(transport.payloads.size(), 2);
        QVERIFY(transport.payloads.last().contains(u"\"activity\":null"_s));
        QTRY_VERIFY(service.idle());
        // Nothing is shown any more, so clearing again says nothing.
        service.clear();
        QTest::qWait(30);
        QCOMPARE(transport.payloads.size(), 2);
    }

    void nothingIsShownWhileItIsOff() {
        FakeTransport transport;
        PresenceService service(false, transport, 10);
        service.setMedia(arrival());
        service.update(playing(), 1000);
        QTest::qWait(30);
        QVERIFY(transport.payloads.isEmpty());
        // Nor when playback stops: there is nothing to take back, and
        // Discord is not told Halo is running.
        service.clear();
        service.shutdown(50);
        QVERIFY(transport.payloads.isEmpty());
    }

    // Discord not running: an activity that never got there needs no clear,
    // so stopping does not leave a clear being tried again for good.
    void whatNeverArrivedIsNotCleared() {
        FakeTransport transport;
        transport.failuresRemaining = 1;
        PresenceService service(true, transport, 1000);
        service.setMedia(arrival());
        service.update(playing(), 1000);
        QTRY_COMPARE(transport.payloads.size(), 1);
        QTest::qWait(30);
        service.clear();
        QTest::qWait(30);
        QCOMPARE(transport.payloads.size(), 1);
        QVERIFY(service.idle());
    }

    void shutdownClearsWhatIsShown() {
        FakeTransport transport;
        PresenceService service(true, transport, 10);
        service.setMedia(arrival());
        service.update(playing(), 1000);
        QTRY_COMPARE(transport.payloads.size(), 1);
        service.shutdown();
        QCOMPARE(transport.payloads.size(), 2);
        QVERIFY(transport.payloads.last().contains(u"\"activity\":null"_s));
    }

    void theIpcTransportShakesHandsAndDeliversAcrossAPipe() {
        const QString prefix = u"halo-test-discord-%1-"_s.arg(QCoreApplication::applicationPid());
        FakeDiscord discord(prefix + u"3"_s);  // The first pipes have nobody on them.
        IpcTransport transport(prefix);
        PresenceService service(true, transport, 50);
        service.setMedia(arrival());
        service.update(playing(), 1000);
        QTRY_COMPARE_WITH_TIMEOUT(discord.commands.size(), 1, 5000);
        QVERIFY(discord.commands.first().contains(u"Arrival"_s));
        // The open connection is reused for the next command.
        service.update(playing(2, 500.0), 1010);
        QTRY_COMPARE_WITH_TIMEOUT(discord.commands.size(), 2, 5000);
    }

    void aRefusedPosterIsRetriedWithTheHaloArtwork() {
        const QString prefix =
            u"halo-test-discord-art-%1-"_s.arg(QCoreApplication::applicationPid());
        FakeDiscord discord(prefix + u"0"_s);
        discord.refusals = 1;
        IpcTransport transport(prefix);
        PresenceService service(true, transport, 50);
        PresenceMedia media = arrival();
        media.posterUrl = u"https://images.example.com/posters/arrival.jpg"_s;
        service.setMedia(media);
        service.update(playing(), 1000);
        QTRY_COMPARE_WITH_TIMEOUT(discord.commands.size(), 2, 5000);
        QVERIFY(discord.commands.first().contains(u"images.example.com"_s));
        QVERIFY(discord.commands.last().contains(u"\"large_image\":\"halo\""_s));
    }

    void noDiscordMeansEveryDeliveryFailsQuietly() {
        const QString prefix =
            u"halo-test-discord-none-%1-"_s.arg(QCoreApplication::applicationPid());
        IpcTransport transport(prefix);
        bool answered = false;
        bool delivered = true;
        transport.send(QString::fromLatin1(kApplicationId), u"{}"_s, [&](bool ok) {
            answered = true;
            delivered = ok;
        });
        QTRY_VERIFY_WITH_TIMEOUT(answered, 5000);
        QVERIFY(!delivered);
    }
};

QTEST_MAIN(DiscordServiceTest)
#include "tst_discord_service.moc"
