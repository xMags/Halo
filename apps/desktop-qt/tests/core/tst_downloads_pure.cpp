#include "downloads/Containment.h"
#include "downloads/DefaultFolder.h"
#include "downloads/HttpAnswer.h"
#include "downloads/Naming.h"
#include "downloads/RateWindow.h"
#include "downloads/Redirect.h"
#include "downloads/SpaceWatch.h"

#include <QDir>
#include <QTemporaryDir>
#include <QTest>

using namespace halo::core::downloads;
using Qt::Literals::StringLiterals::operator""_s;

// The tests of naming.rs, rate.rs, redirect.rs and containment.rs.

namespace {
const QString kSource = u"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"_s;
const QString kAccount = u"fedcba9876543210fedcba9876543210fedcba9876543210fedcba9876543210"_s;
}  // namespace

class NamingTest : public QObject {
    Q_OBJECT
private slots:
    void theSpaceNeededIsWhatIsStillToComeUnlessThePartHoldsItAll() {
        constexpr quint64 kMiB = 1024ULL * 1024;
        // Held on the volume already: only the chunk in hand.
        QCOMPARE(spaceNeeded(true, 4096, 10 * kMiB, 100 * kMiB, std::nullopt), quint64{4096});
        // Sparse or growing: everything still to come.
        QCOMPARE(spaceNeeded(false, 4096, 10 * kMiB, 100 * kMiB, std::nullopt), 90 * kMiB);
        // No stated size: the add-on's estimate stands in for it.
        QCOMPARE(spaceNeeded(false, 4096, 10 * kMiB, 0, 50 * kMiB), 40 * kMiB);
        // Past every estimate, or with none: never less than the chunk.
        QCOMPARE(spaceNeeded(false, 4096, 60 * kMiB, 0, 50 * kMiB), quint64{4096});
        QCOMPARE(spaceNeeded(false, 4096, 60 * kMiB, 0, std::nullopt), quint64{4096});
    }

    void headersThatBelongToTheTransferAreNeverTakenFromAnAddon() {
        QVERIFY(ownedByTransfer("Range"));
        QVERIFY(ownedByTransfer("accept-encoding"));
        QVERIFY(ownedByTransfer(" If-Range "));
        QVERIFY(ownedByTransfer("Transfer-Encoding"));
        QVERIFY(ownedByTransfer("Host"));
        QVERIFY(!ownedByTransfer("Referer"));
        QVERIFY(!ownedByTransfer("Authorization"));
        QVERIFY(!ownedByTransfer("X-Range"));
    }

    void fileNamesAreSingleSafeComponentsWithKnownExtensions() {
        QString name =
            downloadFileName(u"../../bad name.exe"_s, u"movie:1"_s, kSource, kAccount, 1);
        QVERIFY(isSafeFileName(name));
        QCOMPARE(name, u"bad_name-0123456789ab-fedcba98.mkv"_s);
        name = downloadFileName(u"Show\\S01E01.1080p.MP4"_s, u"tt1:1:1"_s, kSource, kAccount, 1);
        QCOMPARE(name, u"S01E01.1080p-0123456789ab-fedcba98.mp4"_s);
    }

    void theAccountSegmentSeparatesTwoAccountsSavingOneSource() {
        const QString first = downloadFileName(u"film.mkv"_s, u"movie:1"_s, kSource, kAccount, 1);
        const QString second = downloadFileName(u"film.mkv"_s, u"movie:1"_s, kSource, kSource, 1);
        QVERIFY(first != second);
        QVERIFY(
            downloadFileName(u"film.mkv"_s, u"m"_s, kSource, kAccount, 3).endsWith(u"-3.mkv"_s));
    }

    void aVideoIdStandsInForAMissingReleaseName() {
        QCOMPARE(downloadFileName({}, u"tt0903747:1:1"_s, kSource, kAccount, 1),
                 u"tt0903747_1_1-0123456789ab-fedcba98.mkv"_s);
    }

    void onlyOnePlainComponentIsASafeFileName() {
        QVERIFY(isSafeFileName(u"film.mkv"_s));
        QVERIFY(!isSafeFileName({}));
        QVERIFY(!isSafeFileName(u".."_s));
        QVERIFY(!isSafeFileName(u"sub/film.mkv"_s));
        QVERIFY(!isSafeFileName(u"sub\\film.mkv"_s));
        QVERIFY(!isSafeFileName(u"C:film.mkv"_s));
        QVERIFY(!isSafeFileName(u"C:\\film.mkv"_s));
    }

    void subtitleLanguagesCannotCarryPathSeparators() {
        QCOMPARE(safeLanguage(u"..\\..\\evil"_s), u"______evil"_s);
        QCOMPARE(safeLanguage(u"pt-BR"_s), u"pt-BR"_s);
        QCOMPARE(safeLanguage({}), u"und"_s);
        QCOMPARE(safeLanguage(QString(100, u'x')).size(), kMaxLanguageChars);
    }

    void subtitleExtensionsIgnoreQueriesAndDefaultToSrt() {
        QCOMPARE(subtitleExtension(u"https://s.test/a.ASS?token=1.srt"_s), u"ass"_s);
        QCOMPARE(subtitleExtension(u"https://s.test/a.vtt#t=1"_s), u"vtt"_s);
        QCOMPARE(subtitleExtension(u"https://s.test/download/12345"_s), u"srt"_s);
        QCOMPARE(subtitleExtension(u"https://s.test/a.exe"_s), u"srt"_s);
    }

    void folderNamesAreSafeForWindowsAndReadLikeTheTitle() {
        QCOMPARE(downloadFolderName(u"Spider-Man: No Way Home"_s), u"Spider-Man - No Way Home"_s);
        QCOMPARE(downloadFolderName(u"  What / If?  "_s), u"What If"_s);
        QCOMPARE(downloadFolderName(u"Line\tbreak\nhere"_s), u"Line break here"_s);
        QCOMPARE(downloadFolderName(u"Mr. Robot..."_s), u"Mr. Robot"_s);
        QCOMPARE(downloadFolderName(u".."_s), u"Video"_s);
        QCOMPARE(downloadFolderName({}), u"Video"_s);
        QCOMPARE(downloadFolderName(u"<>|*"_s), u"Video"_s);
        QCOMPARE(downloadFolderName(u"Am\u00E9lie"_s), u"Am\u00E9lie"_s);
        QCOMPARE(downloadFolderName(u"Con"_s), u"Con_"_s);
        QCOMPARE(downloadFolderName(u"Nul.2019"_s), u"Nul.2019_"_s);
        QCOMPARE(downloadFolderName(u"COM3"_s), u"COM3_"_s);
        QCOMPARE(downloadFolderName(u"COM0"_s), u"COM0"_s);
        QCOMPARE(downloadFolderName(u"Console"_s), u"Console"_s);
        QString repeated;
        for (int index = 0; index < 60; ++index) {
            repeated += u"a "_s;
        }
        const QString longName = downloadFolderName(repeated);
        QVERIFY(longName.size() <= kMaxFolderChars);
        QVERIFY(!longName.endsWith(u' '));
        for (const QString& title : {u"Spider-Man: No Way Home"_s, u"../.."_s, u"C:\\Windows"_s}) {
            QVERIFY2(isSafeFileName(downloadFolderName(title)), qPrintable(title));
        }
    }
};

class RateWindowTest : public QObject {
    Q_OBJECT
private slots:
    void aSteadyTransferReportsItsSteadyRate() {
        RateWindow rate(3000, 0, 0);
        quint64 last = 0;
        for (quint64 tick = 1; tick <= 20; ++tick) {
            last = rate.record(static_cast<qint64>(250 * tick), 250'000 * tick);
        }
        QCOMPARE(last, quint64{1'000'000});
    }

    void aBurstIsAveragedOverTheWindowRatherThanReportedRaw() {
        RateWindow rate(3000, 0, 0);
        rate.record(1000, 1'000'000);
        rate.record(2000, 2'000'000);
        // A 5 MB burst in the last quarter second reads as 40 MB/s raw.
        QVERIFY(rate.record(2250, 7'000'000) < 4'000'000);
    }

    void oldSamplesLeaveTheWindow() {
        RateWindow rate(3000, 0, 0);
        for (quint64 second = 1; second <= 10; ++second) {
            rate.record(static_cast<qint64>(second * 1000), 10'000'000 * second);
        }
        quint64 value = 0;
        for (quint64 second = 11; second <= 14; ++second) {
            value = rate.record(static_cast<qint64>(second * 1000), 100'000'000);
        }
        QCOMPARE(value, quint64{0});
    }

    void goingBackwardsRestartsTheMeasurement() {
        RateWindow rate(3000, 0, 5000);
        QCOMPARE(rate.record(1000, 1000), quint64{0});
        QCOMPARE(rate.record(2000, 3000), quint64{2000});
    }
};

class RedirectTest : public QObject {
    Q_OBJECT
private slots:
    void aRelativeLocationStaysOnTheOrigin() {
        const auto target = nextRedirectTarget(QUrl(u"https://cdn.test/a/b"_s), u"/c?d=1"_s, 0);
        QVERIFY(target.has_value());
        QCOMPARE(target->url.toString(), u"https://cdn.test/c?d=1"_s);
        QVERIFY(target->sameOrigin);
    }

    void anotherHostOrPortIsANewOrigin() {
        const QUrl current(u"https://cdn.test/a"_s);
        QVERIFY(!nextRedirectTarget(current, u"https://other.test/a"_s, 0)->sameOrigin);
        QVERIFY(!nextRedirectTarget(current, u"https://cdn.test:8443/a"_s, 0)->sameOrigin);
        QVERIFY(nextRedirectTarget(current, u"https://CDN.test:443/b"_s, 0)->sameOrigin);
    }

    void steppingDownFromHttpsOrToAnotherSchemeIsRefused() {
        const QUrl current(u"https://cdn.test/a"_s);
        QVERIFY(!nextRedirectTarget(current, u"http://cdn.test/a"_s, 0).has_value());
        QVERIFY(!nextRedirectTarget(current, u"file:///C:/Windows/win.ini"_s, 0).has_value());
        QVERIFY(nextRedirectTarget(QUrl(u"http://cdn.test/a"_s), u"https://cdn.test/a"_s, 0)
                    .has_value());
    }

    void theHopLimitAndMalformedLocationsStopTheChain() {
        const QUrl current(u"https://cdn.test/a"_s);
        QVERIFY(!nextRedirectTarget(current, u"/b"_s, kMaxRedirects).has_value());
        QVERIFY(!nextRedirectTarget(current, {}, 0).has_value());
        QVERIFY(!nextRedirectTarget(current, QString(u"/b") + QChar(u'\0') + u"c", 0).has_value());
        QVERIFY(isRedirectStatus(307));
        QVERIFY(!isRedirectStatus(304));
    }
};

class ContainmentTest : public QObject {
    Q_OBJECT
private slots:
    void aFileInsideARootIsContained() {
        const QStringList approved{u"D:\\Halo\\Downloads"_s};
        QVERIFY(isWithinApprovedRoot(u"D:\\Halo\\Downloads\\film.mkv"_s, approved));
        QVERIFY(isWithinApprovedRoot(u"d:\\halo\\downloads\\Film.MKV"_s, approved));
        QVERIFY(isWithinApprovedRoot(u"/home/dev/Halo/film.mkv"_s, {u"/home/dev/halo"_s}));
    }

    void aSiblingThatSharesAPrefixIsNotContained() {
        const QStringList approved{u"D:\\Halo\\Downloads"_s};
        QVERIFY(!isWithinApprovedRoot(u"D:\\Halo\\Downloads2\\film.mkv"_s, approved));
        QVERIFY(!isWithinApprovedRoot(u"D:\\Halo\\film.mkv"_s, approved));
    }

    void climbingOutWithParentComponentsIsNotContained() {
        const QStringList approved{u"D:\\Halo\\Downloads"_s};
        QVERIFY(
            !isWithinApprovedRoot(u"D:\\Halo\\Downloads\\..\\..\\Windows\\system.ini"_s, approved));
        QVERIFY(!isWithinApprovedRoot(u"D:\\..\\..\\x"_s, approved));
    }

    void relativePathsAndRelativeRootsNeverMatch() {
        QVERIFY(!isWithinApprovedRoot(u"film.mkv"_s, {u"D:\\Halo"_s}));
        QVERIFY(!isWithinApprovedRoot(u"D:\\Halo\\film.mkv"_s, {u"Halo"_s}));
        QVERIFY(!isWithinApprovedRoot(u"D:film.mkv"_s, {u"D:\\"_s}));
    }

    void verbatimAndPlainFormsOfOneDriveAgree() {
        QVERIFY(isWithinApprovedRoot(u"D:\\Halo\\film.mkv"_s, {u"\\\\?\\D:\\Halo"_s}));
        QVERIFY(samePath(u"\\\\?\\D:\\Halo\\a.mkv"_s, u"d:\\halo\\.\\A.mkv"_s));
        QCOMPARE(stripVerbatim(u"\\\\?\\D:\\Halo"_s), u"D:\\Halo"_s);
        QCOMPARE(stripVerbatim(u"\\\\?\\UNC\\nas\\share\\Halo"_s), u"\\\\nas\\share\\Halo"_s);
        QVERIFY(isWithinApprovedRoot(u"\\\\NAS\\Share\\Halo\\a.mkv"_s,
                                     {u"\\\\?\\UNC\\nas\\share\\Halo"_s}));
    }

    void aMissingFileInsideARealRootPassesTheResolvedCheck() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QStringList resolved = resolveRoots({root.path()});
        QVERIFY(isContained(root.path() + u"/gone.mkv"_s, resolved));
        QTemporaryDir other;
        QVERIFY(!isContained(other.path() + u"/elsewhere.mkv"_s, resolved));
    }

    void aLinkInsideARootIsNotContained() {
        QTemporaryDir root;
        QTemporaryDir outside;
        QVERIFY(root.isValid() && outside.isValid());
        QFile target(outside.path() + u"/real.mkv"_s);
        QVERIFY(target.open(QIODevice::WriteOnly));
        target.close();
        const QString link = root.path() + u"/link.mkv"_s;
        if (!QFile::link(target.fileName(), link)) {
            QSKIP("this machine cannot make a link (Windows needs a shortcut-free symlink right)");
        }
        // A Qt link on Windows is a shortcut (.lnk), which is not a symlink: only
        // a real symbolic link can escape, so assert only when it is one.
        if (QFileInfo(link).isSymLink()) {
            QVERIFY(!isContained(link, resolveRoots({root.path()})));
        }
    }
};

class HttpAnswerTest : public QObject {
    Q_OBJECT

private slots:
    void contentRangeIsParsedAndImpossibleRangesAreRefused() {
        const auto good = parseContentRange(u"bytes 100-199/1000"_s);
        QVERIFY(good.has_value());
        QCOMPARE(good->start, quint64(100));
        QCOMPARE(good->end, quint64(199));
        QCOMPARE(good->total, quint64(1000));
        QVERIFY(parseContentRange(u"  bytes 0-0/1  "_s).has_value());
        QVERIFY(!parseContentRange(u"bytes 200-100/1000"_s).has_value());
        QVERIFY(!parseContentRange(u"bytes 0-1000/1000"_s).has_value());
        QVERIFY(!parseContentRange(u"bytes 0-1/0"_s).has_value());
        // A number past 64 bits is refused, not read as 0.
        QVERIFY(!parseContentRange(u"bytes 99999999999999999999-5/10"_s).has_value());
        QVERIFY(!parseContentRange(u"bytes 0-99999999999999999999/10"_s).has_value());
        QVERIFY(!parseContentRange(u"bytes */1000"_s).has_value());
        QVERIFY(!parseContentRange(u"items 0-1/10"_s).has_value());
        QVERIFY(!parseContentRange(QString()).has_value());
    }

    void aRangedAnswerMustContinueTheSavedObject() {
        const auto range = parseContentRange(u"bytes 100-199/1000"_s);
        const ExpectedRange expected{100, 1000, u"\"v1\""_s};
        QVERIFY(continuesObject(range, "100", u"\"v1\""_s, expected));
        // No length and no validator in the answer say nothing against it.
        QVERIFY(continuesObject(range, QByteArray(), QString(), expected));
        QVERIFY(continuesObject(range, "100", u"\"v1\""_s, {100, 0, QString()}));
        QVERIFY(!continuesObject(std::nullopt, "100", u"\"v1\""_s, expected));
        QVERIFY(!continuesObject(range, "100", u"\"v1\""_s, {101, 1000, u"\"v1\""_s}));
        QVERIFY(!continuesObject(range, "100", u"\"v1\""_s, {100, 999, u"\"v1\""_s}));
        QVERIFY(!continuesObject(range, "99", u"\"v1\""_s, expected));
        QVERIFY(!continuesObject(range, "100", u"\"v2\""_s, expected));
    }

    void onlyAStrongETagOrALastModifiedIsAValidator() {
        QCOMPARE(validatorOf("\"a\"", "Tue, 01 Dec 2026 10:00:00 GMT"), u"\"a\""_s);
        QCOMPARE(validatorOf("W/\"a\"", "Tue, 01 Dec 2026 10:00:00 GMT"),
                 u"Tue, 01 Dec 2026 10:00:00 GMT"_s);
        QCOMPARE(validatorOf("W/\"a\"", QByteArray()), QString());
    }

    void statusesAreClassifiedForRetry() {
        QCOMPARE(classify(206).verdict, Verdict::Ok);
        QCOMPARE(classify(403).verdict, Verdict::Permanent);
        QCOMPARE(classify(403).failure, Failure::SourceExpired);
        // A missing file is refused, not expired: a retry stays on offer.
        QCOMPARE(classify(404).verdict, Verdict::Permanent);
        QCOMPARE(classify(404).failure, Failure::SourceRejected);
        QVERIFY(!requiresNewSource(classify(404).failure));
        QCOMPARE(classify(416).failure, Failure::InvalidRange);
        QCOMPARE(classify(429).verdict, Verdict::Retryable);
        QCOMPARE(classify(503).failure, Failure::ServerUnavailable);
        QCOMPARE(classify(418).failure, Failure::SourceRejected);
    }

    void aShortPlaceholderForALargeVideoIsAStandIn() {
        constexpr quint64 kMiB = 1024ULL * 1024;
        QVERIFY(isStandInForVideo(2 * kMiB, 2048 * kMiB));
        // Not judged without a hint, or with a hint too small to tell.
        QVERIFY(!isStandInForVideo(2 * kMiB, std::nullopt));
        QVERIFY(!isStandInForVideo(2 * kMiB, 400 * kMiB));
        // A size that is no placeholder, or that states nothing.
        QVERIFY(!isStandInForVideo(5 * kMiB, 4096 * kMiB));
        QVERIFY(!isStandInForVideo(4 * kMiB, 300 * kMiB));
        QVERIFY(!isStandInForVideo(0, 2048 * kMiB));
    }

    void aPlaceholderFailureKeepsItsNameAndOffersARetry() {
        QCOMPARE(failureName(Failure::SourceNotReady), u"source_not_ready"_s);
        QCOMPARE(failureFromName(u"source_not_ready"_s), std::optional(Failure::SourceNotReady));
        QCOMPARE(failureFromName(u"unknown"_s), std::optional(Failure::Unknown));
        QVERIFY(!requiresNewSource(Failure::SourceNotReady));
        QVERIFY(failureMessage(Failure::SourceNotReady).contains(u"placeholder"_s));
    }
};

class DefaultFolderTest : public QObject {
    Q_OBJECT

private slots:
    void aPosterSidecarSitsBesideTheVideoUnderItsName() {
        QCOMPARE(posterSidecarPath(u"C:/v/Film/Film.1080p.mkv"_s),
                 u"C:/v/Film/Film.1080p.poster.jpg"_s);
        QCOMPARE(posterSidecarPath(u"/home/a/Show/S01E02.mp4"_s),
                 u"/home/a/Show/S01E02.poster.jpg"_s);
    }

    void theLogoAndTheArtSitBesideTheVideoUnderItsName() {
        QCOMPARE(sidecarPath(u"C:/v/Film/Film.1080p.mkv"_s, SidecarKind::Logo),
                 u"C:/v/Film/Film.1080p-clearlogo.png"_s);
        QCOMPARE(sidecarPath(u"/home/a/Show/S01E02.mp4"_s, SidecarKind::Art),
                 u"/home/a/Show/S01E02-fanart.jpg"_s);
    }

    void onlyAnHttpsPictureIsFetched() {
        QVERIFY(isSidecarSourceUrl(u"https://image.tmdb.org/t/p/w1280/a.jpg"_s));
        QVERIFY(!isSidecarSourceUrl(u"http://image.tmdb.org/t/p/w1280/a.jpg"_s));
        QVERIFY(!isSidecarSourceUrl(u"file:///C:/Windows/a.jpg"_s));
        QVERIFY(!isSidecarSourceUrl(u"https:///a.jpg"_s));
        QVERIFY(!isSidecarSourceUrl(QString()));
        QVERIFY(!isSidecarSourceUrl(u"https://a.example/"_s + QString(5000, u'a')));
    }

    void theDefaultIsVideosUnlessItIsSynced() {
        // Absolute on every platform: a folder under the system's temp folder.
        const QString base = QDir::cleanPath(QDir::tempPath()) + u"/halo-users/a"_s;
        const QString home = base;
        const QStringList synced{base + u"/OneDrive"_s};
        QCOMPARE(
            chooseDefaultFolder(base + u"/Videos"_s, home, synced, u"Halo"_s, u"Halo Downloads"_s),
            base + u"/Videos/Halo"_s);
        QCOMPARE(chooseDefaultFolder(base + u"/OneDrive/Videos"_s, home, synced, u"Halo"_s,
                                     u"Halo Downloads"_s),
                 base + u"/Halo Downloads"_s);
        // A sibling that only shares the prefix is not synced.
        QCOMPARE(chooseDefaultFolder(base + u"/OneDrive2/Videos"_s, home, synced, u"Halo"_s,
                                     u"Halo Downloads"_s),
                 base + u"/OneDrive2/Videos/Halo"_s);
        // No Videos folder: the profile; nothing known: nothing.
        QCOMPARE(chooseDefaultFolder(QString(), home, {}, u"Halo"_s, u"Halo Downloads"_s),
                 base + u"/Halo Downloads"_s);
        QVERIFY(chooseDefaultFolder(QString(), QString(), {}, u"Halo"_s, u"Halo Downloads"_s)
                    .isEmpty());
        QVERIFY(
            chooseDefaultFolder(u"relative/Videos"_s, QString(), {}, u"Halo"_s, u"Halo Downloads"_s)
                .isEmpty());
    }
};

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    int status = 0;
    {
        NamingTest test;
        status |= QTest::qExec(&test, argc, argv);
    }
    {
        RateWindowTest test;
        status |= QTest::qExec(&test, argc, argv);
    }
    {
        RedirectTest test;
        status |= QTest::qExec(&test, argc, argv);
    }
    {
        ContainmentTest test;
        status |= QTest::qExec(&test, argc, argv);
    }
    {
        HttpAnswerTest test;
        status |= QTest::qExec(&test, argc, argv);
    }
    {
        DefaultFolderTest test;
        status |= QTest::qExec(&test, argc, argv);
    }
    return status;
}

#include "tst_downloads_pure.moc"
