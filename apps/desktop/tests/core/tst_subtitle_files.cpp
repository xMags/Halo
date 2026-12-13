#include "TestHttpSource.h"
#include "subtitles/SubtitleFiles.h"

#include <QFile>
#include <QTest>

using halo::core::SubtitleFiles;
using halo::testing::TestHttpSource;
using Qt::Literals::StringLiterals::operator""_s;

namespace {

/// Runs one fetch to its end; nothing when `done` never ran.
std::optional<std::optional<QString>> fetched(SubtitleFiles& files, const QUrl& url) {
    std::optional<std::optional<QString>> result;
    files.fetch(url, [&result](std::optional<QString> path) { result.emplace(std::move(path)); });
    static_cast<void>(QTest::qWaitFor([&result] { return result.has_value(); }, 5000));
    return result;
}

QByteArray readAll(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

}  // namespace

class SubtitleFilesTest : public QObject {
    Q_OBJECT

private slots:
    void aSubtitleIsKeptAsAFileAskedForWithNoHeadersOfTheStream() {
        TestHttpSource host;
        QVERIFY(host.listen());
        host.body = "1\n00:00:01,000 --> 00:00:02,000\nHello\n";
        SubtitleFiles files;
        const auto result = fetched(files, QUrl(host.url(u"/en.srt"_s)));
        QVERIFY(result.has_value() && result->has_value());
        QVERIFY(result->value().endsWith(u".srt"_s));
        QCOMPARE(readAll(**result), host.body);
        const auto& headers = host.seen.back().headers;
        QVERIFY(!headers.contains("cookie"));
        QVERIFY(!headers.contains("authorization"));
    }

    void onlyWebAddressesAreFetched() {
        SubtitleFiles files;
        for (const QString& url : {u"file:///C:/Windows/win.ini"_s, u"edl://x"_s,
                                   u"av://lavfi:anullsrc"_s, u"//host/share/a.srt"_s}) {
            const auto result = fetched(files, QUrl(url));
            QVERIFY2(result.has_value() && !result->has_value(), qPrintable(url));
        }
    }

    void aFileOverTheLimitIsRefused() {
        TestHttpSource host;
        QVERIFY(host.listen());
        host.body = QByteArray(SubtitleFiles::kMaximumBytes + 1, 'a');
        SubtitleFiles files;
        const auto result = fetched(files, QUrl(host.url(u"/big.srt"_s)));
        QVERIFY(result.has_value() && !result->has_value());
    }

    void aFailedAnswerGivesNoFile() {
        TestHttpSource host;
        QVERIFY(host.listen());
        host.statuses = {404};
        SubtitleFiles files;
        const auto result = fetched(files, QUrl(host.url(u"/gone.srt"_s)));
        QVERIFY(result.has_value() && !result->has_value());
    }

    void cancellingDropsTheFetchesAndTheFiles() {
        TestHttpSource host;
        QVERIFY(host.listen());
        host.body = "WEBVTT\n";
        SubtitleFiles files;
        const auto kept = fetched(files, QUrl(host.url(u"/a.vtt"_s)));
        QVERIFY(kept.has_value() && kept->has_value());
        host.silentRequests = 1;
        bool called = false;
        files.fetch(QUrl(host.url(u"/b.vtt"_s)),
                    [&called](std::optional<QString>) { called = true; });
        QTest::qWait(50);
        files.cancelAll();
        QTest::qWait(100);
        QVERIFY(!called);
        QVERIFY(!QFile::exists(**kept));
    }
};

QTEST_GUILESS_MAIN(SubtitleFilesTest)
#include "tst_subtitle_files.moc"
