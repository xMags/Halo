#include "mpv/DecoderMemory.h"
#include "mpv/MpvPlayer.h"

#include <QByteArray>
#include <QDateTime>
#include <QFile>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>
#include <QTest>

#include <clocale>
#include <cstdint>

namespace {

void appendLittleEndian(QByteArray& out, std::uint32_t value, int bytes) {
    for (int index = 0; index < bytes; ++index) {
        out.append(static_cast<char>((value >> (8 * index)) & 0xFFU));
    }
}

/// A silent mono 8 kHz WAV `seconds` long: a seekable file of known length.
QString writeSilence(const QTemporaryDir& dir, const QString& name, int seconds) {
    constexpr std::uint32_t kRate = 8000;
    const std::uint32_t dataBytes = kRate * 2U * static_cast<std::uint32_t>(seconds);
    QByteArray wav;
    wav.append("RIFF");
    appendLittleEndian(wav, 36U + dataBytes, 4);
    wav.append("WAVEfmt ");
    appendLittleEndian(wav, 16, 4);
    appendLittleEndian(wav, 1, 2);  // PCM
    appendLittleEndian(wav, 1, 2);  // mono
    appendLittleEndian(wav, kRate, 4);
    appendLittleEndian(wav, kRate * 2U, 4);
    appendLittleEndian(wav, 2, 2);
    appendLittleEndian(wav, 16, 2);
    wav.append("data");
    appendLittleEndian(wav, dataBytes, 4);
    wav.append(QByteArray(static_cast<qsizetype>(dataBytes), '\0'));
    const QString path = dir.filePath(name);
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(wav) != wav.size()) {
        return {};
    }
    return path;
}

}  // namespace

class MpvPlayerTest final : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        // As the app does at its start: libmpv refuses to start unless
        // numbers are read the C way, and Qt set the system's locale.
        std::setlocale(LC_NUMERIC, "C");
    }

    void decoderChoiceAppliesAtTheNextOpen() {
        bool enabled = false;
        halo::mpv::MpvPlayer player([&enabled] { return enabled; });
        QVERIFY2(player.available(), qPrintable(player.errorText()));
        QCOMPARE(player.propertyString("dscale"), QStringLiteral("lanczos"));
        // Audio only keeps this test independent of a display and GPU. Read
        // the decoder policy, not whether this PC can accelerate a codec.
        QVERIFY(player.setPropertyString("ao", "null"));
        QSignalSpy loaded(&player, &halo::mpv::MpvPlayer::fileLoaded);
        QSignalSpy finished(&player, &halo::mpv::MpvPlayer::shutdownFinished);
        const QString source = QStringLiteral("av://lavfi:anullsrc");
        player.loadFile(source);
        QTRY_COMPARE(loaded.count(), 1);
        QCOMPARE(player.propertyString("hwdec"), QStringLiteral("no"));

        enabled = true;
        QCOMPARE(player.propertyString("hwdec"), QStringLiteral("no"));
        player.loadFile(source);
        QTRY_COMPARE(loaded.count(), 2);
        QCOMPARE(player.propertyString("hwdec"), QStringLiteral("auto-safe"));

        enabled = false;
        QCOMPARE(player.propertyString("hwdec"), QStringLiteral("auto-safe"));
        player.loadFile(source);
        QTRY_COMPARE(loaded.count(), 3);
        QCOMPARE(player.propertyString("hwdec"), QStringLiteral("no"));

        player.shutdown();
        player.shutdown();
        player.loadFile(source);
        QTRY_COMPARE(finished.count(), 1);
        QCOMPARE(loaded.count(), 3);
    }

    // Codecs whose hardware decoder failed here are taken out of what mpv may
    // decode in hardware; when every codec failed, files open in software.
    void rememberedFailuresNarrowTheHardwareDecoders() {
        QByteArray stored;
        halo::mpv::DecoderMemory memory(QStringLiteral("test"), {},
                                        [&stored](const QByteArray& next) { stored = next; });
        halo::mpv::MpvPlayer player([] { return true; }, &memory);
        QVERIFY2(player.available(), qPrintable(player.errorText()));
        QVERIFY(player.setPropertyString("ao", "null"));
        const QStringList all = player.propertyString("hwdec-codecs").split(u',');
        QSignalSpy loaded(&player, &halo::mpv::MpvPlayer::fileLoaded);
        const QString source = QStringLiteral("av://lavfi:anullsrc");

        memory.recordFailure(QStringLiteral("hevc"), QDateTime::currentMSecsSinceEpoch());
        player.loadFile(source);
        QTRY_COMPARE(loaded.count(), 1);
        QCOMPARE(player.propertyString("hwdec"), QStringLiteral("auto-safe"));
        const QStringList allowed = player.propertyString("hwdec-codecs").split(u',');
        QVERIFY(!allowed.contains(QStringLiteral("hevc")));
        QVERIFY(allowed.contains(QStringLiteral("h264")));
        QCOMPARE(allowed.size(), all.size() - 1);
        // Sound alone starts no video decoder: nothing is marked.
        QVERIFY(!stored.contains("attempt"));

        memory.recordFailure(QString(), QDateTime::currentMSecsSinceEpoch());
        player.loadFile(source);
        QTRY_COMPARE(loaded.count(), 2);
        QCOMPARE(player.propertyString("hwdec"), QStringLiteral("no"));

        memory.forget();
        player.loadFile(source);
        QTRY_COMPARE(loaded.count(), 3);
        QCOMPARE(player.propertyString("hwdec"), QStringLiteral("auto-safe"));
        QVERIFY(player.propertyString("hwdec-codecs").split(u',').contains(QStringLiteral("hevc")));
        QVERIFY(!player.hardwareDecoding());
        // Nothing to leave: the request does nothing.
        player.useSoftwareDecoding();
        QVERIFY(memory.blockedCodecs(QDateTime::currentMSecsSinceEpoch()).isEmpty());

        QSignalSpy finished(&player, &halo::mpv::MpvPlayer::shutdownFinished);
        player.shutdown();
        QTRY_COMPARE(finished.count(), 1);
    }

    void theNextFileStartsPlayingWhateverTheLastWasLeftAt() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString first = writeSilence(dir, QStringLiteral("first.wav"), 4);
        const QString second = writeSilence(dir, QStringLiteral("second.wav"), 4);
        QVERIFY(!first.isEmpty() && !second.isEmpty());
        halo::mpv::MpvPlayer player([] { return false; });
        QVERIFY2(player.available(), qPrintable(player.errorText()));
        QVERIFY(player.setPropertyString("ao", "null"));
        QSignalSpy loaded(&player, &halo::mpv::MpvPlayer::fileLoaded);
        QSignalSpy ended(&player, &halo::mpv::MpvPlayer::endReached);

        // Played out: `keep-open` pauses on the last frame.
        player.loadFile(first);
        QTRY_COMPARE(loaded.count(), 1);
        QTRY_VERIFY(player.duration() > 3.0);
        player.seekAbsolute(player.duration() - 0.5);
        QTRY_COMPARE_WITH_TIMEOUT(ended.count(), 1, 10000);
        QTRY_VERIFY(player.paused());
        player.loadFile(second);
        QTRY_COMPARE(loaded.count(), 2);
        QTRY_VERIFY(!player.paused());
        QTRY_VERIFY(player.position() > 0.3);

        // Paused by hand, then another file chosen.
        player.setPaused(true);
        QTRY_VERIFY(player.paused());
        player.loadFile(first);
        QTRY_COMPARE(loaded.count(), 3);
        QTRY_VERIFY(!player.paused());
        QTRY_VERIFY(player.position() > 0.3);

        QSignalSpy finished(&player, &halo::mpv::MpvPlayer::shutdownFinished);
        player.shutdown();
        QTRY_COMPARE(finished.count(), 1);
    }

    void seekingBackFromTheEndSaysPlaybackGoesOn() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString file = writeSilence(dir, QStringLiteral("clip.wav"), 4);
        QVERIFY(!file.isEmpty());
        halo::mpv::MpvPlayer player([] { return false; });
        QVERIFY2(player.available(), qPrintable(player.errorText()));
        QVERIFY(player.setPropertyString("ao", "null"));
        QSignalSpy loaded(&player, &halo::mpv::MpvPlayer::fileLoaded);
        QSignalSpy ended(&player, &halo::mpv::MpvPlayer::endReached);
        QSignalSpy left(&player, &halo::mpv::MpvPlayer::endLeft);

        player.loadFile(file);
        QTRY_COMPARE(loaded.count(), 1);
        QTRY_VERIFY(player.duration() > 3.0);
        player.seekAbsolute(player.duration() - 0.5);
        QTRY_COMPARE_WITH_TIMEOUT(ended.count(), 1, 10000);
        QCOMPARE(left.count(), 0);
        player.seekAbsolute(0.0);
        QTRY_COMPARE(left.count(), 1);
        // Played out again, it ends again.
        player.setPaused(false);
        QTRY_COMPARE_WITH_TIMEOUT(ended.count(), 2, 10000);

        // A new file is no move back from the last one's end.
        player.loadFile(file);
        QTRY_COMPARE(loaded.count(), 2);
        QTRY_VERIFY(player.position() > 0.3);
        QCOMPARE(left.count(), 1);

        QSignalSpy finished(&player, &halo::mpv::MpvPlayer::shutdownFinished);
        player.shutdown();
        QTRY_COMPARE(finished.count(), 1);
    }

    void aSeekOnItsWayCountsAsThePlace() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString file = writeSilence(dir, QStringLiteral("long.wav"), 30);
        QVERIFY(!file.isEmpty());
        halo::mpv::MpvPlayer player([] { return false; });
        QVERIFY2(player.available(), qPrintable(player.errorText()));
        QVERIFY(player.setPropertyString("ao", "null"));
        QSignalSpy loaded(&player, &halo::mpv::MpvPlayer::fileLoaded);
        player.loadFile(file);
        QTRY_COMPARE(loaded.count(), 1);
        QTRY_VERIFY(player.duration() > 29.0);
        player.setPaused(true);
        QTRY_VERIFY(player.paused());

        // Before mpv says anything: the point asked for, and a relative
        // seek counted from it.
        QSignalSpy headed(&player, &halo::mpv::MpvPlayer::intendedPositionChanged);
        player.seekAbsolute(12.0);
        QCOMPARE(player.intendedPosition(), 12.0);
        QCOMPARE(headed.count(), 1);
        player.seekRelative(3.0);
        QCOMPARE(player.intendedPosition(), 15.0);
        // Never past either end.
        player.seekRelative(-100.0);
        QCOMPARE(player.intendedPosition(), 0.0);
        player.seekAbsolute(15.0);
        QTRY_VERIFY(qAbs(player.position() - 15.0) < 0.5);
        QVERIFY(qAbs(player.intendedPosition() - 15.0) < 0.5);

        // Landed, the point is forgotten: the place follows playback.
        player.setPaused(false);
        QTRY_VERIFY(player.intendedPosition() > 15.5);
        QCOMPARE(player.intendedPosition(), player.position());

        QSignalSpy finished(&player, &halo::mpv::MpvPlayer::shutdownFinished);
        player.shutdown();
        QTRY_COMPARE(finished.count(), 1);
    }
};

QTEST_GUILESS_MAIN(MpvPlayerTest)
#include "tst_mpv_player.moc"
