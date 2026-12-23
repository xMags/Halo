#include "FakeBrowser.h"
#include "FakeTransport.h"
#include "TestHttpSource.h"
#include "auth/AppSession.h"
#include "auth/SessionManager.h"
#include "models/AppData.h"
#include "models/DownloadsModel.h"

#include <QCryptographicHash>
#include <QJsonObject>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>

#include <memory>
#include <optional>

using halo::app::AppData;
using halo::app::AppSession;
using halo::app::DownloadsModel;
using halo::core::MemorySecretStore;
using halo::core::Result;
using halo::core::SessionManager;
using halo::core::downloads::DataProtector;
using halo::core::downloads::DownloadEngine;
using halo::core::downloads::DownloadService;
using halo::core::downloads::StartRequest;
using halo::core::downloads::Started;
using halo::core::downloads::Status;
using halo::testing::FakeBrowser;
using halo::testing::FakeTransport;
using halo::testing::TestHttpSource;
using Qt::Literals::StringLiterals::operator""_s;

namespace {

constexpr qint64 kNow = 1'800'000'000'000;
constexpr qint64 kDay = 86'400'000;
const QString kServer = u"https://halo.test"_s;
const QString kAccount = u"user-1"_s;

class MarkerProtector final : public DataProtector {
public:
    std::optional<QByteArray> protect(QByteArrayView plain) const override {
        return QByteArray("SEALED:") + plain.toByteArray();
    }
    std::optional<QByteArray> unprotect(QByteArrayView sealed) const override {
        if (!sealed.startsWith("SEALED:")) {
            return std::nullopt;
        }
        return sealed.sliced(7).toByteArray();
    }
};

/// How builds before the session kept a partition keyed an account's downloads.
QString earlierKey() {
    return QString::fromLatin1(QCryptographicHash::hash((kServer + u':' + kAccount).toUtf8(),
                                                        QCryptographicHash::Sha256)
                                   .toHex());
}

bool isMe(const halo::core::HttpRequest& request) {
    return request.url.toString().endsWith(u"/auth/me"_s);
}

Result<halo::core::HttpResponse> meAnswer() {
    return FakeTransport::json(200, QJsonObject{{u"id"_s, kAccount}, {u"username"_s, u"admin"_s}});
}

}  // namespace

/// A saved session starts without the network: the account's downloads are
/// still listed and playable, including those an earlier build saved.
class OfflineDownloadsTest : public QObject {
    Q_OBJECT

private:
    QTemporaryDir dir_;
    MarkerProtector protector_;
    std::shared_ptr<MemorySecretStore> store_ = std::make_shared<MemorySecretStore>();
    FakeBrowser browser_;

    DownloadEngine::Options engineOptions() {
        DownloadEngine::Options opts;
        opts.dataDir = dir_.filePath(u"engine"_s);
        opts.downloadRoot = dir_.filePath(u"files"_s);
        opts.protector = &protector_;
        opts.account = earlierKey();
        opts.spaceReserve = 1024;
        opts.retryDelayMs = 20;
        opts.durableMs = 50;
        return opts;
    }

    std::unique_ptr<SessionManager> manager(const std::shared_ptr<FakeTransport>& transport) {
        return std::make_unique<SessionManager>(SessionManager::Options{
            kServer, transport, store_, &browser_, [] { return kNow; }});
    }

    static bool restore(SessionManager& sessions) {
        std::optional<bool> found;
        sessions.restore([&found](Result<bool> answer) { found = answer && *answer; });
        return QTest::qWaitFor([&found] { return found.has_value(); }, 3000) && *found;
    }

private slots:
    void initTestCase() { QVERIFY(dir_.isValid()); }

    void savedDownloadsAreThereWithoutTheNetwork() {
        // An earlier build: signed in, and a video saved under the account's
        // key, with nothing about it in the session.
        QString jobId;
        {
            const auto transport = std::make_shared<FakeTransport>();
            auto sessions = manager(transport);
            transport->queue.push_back(FakeTransport::json(
                200, {{u"token"_s, u"t1"_s}, {u"expiresAt"_s, static_cast<double>(kNow + 30 * kDay)}}));
            std::optional<bool> signedIn;
            sessions->local().signIn(kServer, u"admin"_s, u"pw"_s,
                                     [&signedIn](auto done) { signedIn = done.has_value(); });
            QVERIFY(QTest::qWaitFor([&] { return signedIn.has_value(); }, 3000) && *signedIn);
            sessions->activate(SessionManager::Kind::Local);
            QVERIFY(sessions->downloadOwner().isEmpty());

            TestHttpSource source;
            QVERIFY(source.listen());
            source.body = QByteArray(200'000, 'v');
            DownloadService service(engineOptions());
            StartRequest request;
            request.media.videoId = u"tt1"_s;
            request.media.itemId = u"movie:tt1"_s;
            request.media.mediaType = u"movie"_s;
            request.media.title = u"Test Film"_s;
            request.media.filename = u"Test.Film.mkv"_s;
            request.source.url = source.url();
            const auto outcome = service.start(request, earlierKey());
            const auto* started = std::get_if<Started>(&outcome);
            QVERIFY(started != nullptr);
            jobId = started->download.jobId;
            QVERIFY(QTest::qWaitFor(
                [&] {
                    const auto record = service.find(jobId);
                    return record.has_value() && record->status == Status::Done;
                },
                8000));
        }

        // This build, online: the server names the account, and its downloads
        // are adopted under that name, which the session keeps.
        {
            const auto transport = std::make_shared<FakeTransport>();
            transport->fallback = [](const halo::core::HttpRequest& request) {
                return isMe(request) ? meAnswer() : FakeTransport::text(404, {});
            };
            auto sessions = manager(transport);
            QVERIFY(restore(*sessions));
            QSettings settings(dir_.filePath(u"online.ini"_s), QSettings::IniFormat);
            AppData data(*sessions, settings);
            DownloadService service(engineOptions());
            DownloadsModel downloads(service, data);
            AppSession app(*sessions);
            app.loadAccount();
            QTRY_COMPARE(downloads.rowCount(), 1);
            QCOMPARE(sessions->downloadOwner(), earlierKey());
        }

        // This build, offline: the server cannot be asked who is signed in.
        const auto transport = std::make_shared<FakeTransport>();
        transport->fallback = [](const halo::core::HttpRequest&) {
            return FakeTransport::networkFailure();
        };
        auto sessions = manager(transport);
        QVERIFY(restore(*sessions));
        QSettings settings(dir_.filePath(u"offline.ini"_s), QSettings::IniFormat);
        AppData data(*sessions, settings);
        DownloadService service(engineOptions());
        DownloadsModel downloads(service, data);
        AppSession app(*sessions);
        app.loadAccount();
        QTRY_VERIFY(std::ranges::any_of(transport->requests, isMe));
        QTest::qWait(50);
        QVERIFY(sessions->accountId().isEmpty());
        QCOMPARE(downloads.rowCount(), 1);
        const QModelIndex row = downloads.index(0);
        QCOMPARE(downloads.data(row, DownloadsModel::JobIdRole).toString(), jobId);
        QVERIFY(downloads.data(row, DownloadsModel::CanPlayRole).toBool());
        QVERIFY(!downloads.fileOf(jobId).isEmpty());
        QCOMPARE(downloads.savedSourceOf(u"tt1"_s).value(u"url"_s).toString(),
                 downloads.fileOf(jobId));
        QVERIFY(downloads.savedSourceOf(u"tt9"_s).isEmpty());

        // Another account's finished download never plays here, not even by
        // its id (an older notification may carry one).
        const auto finish = [&service](const StartRequest& request, const QString& key) {
            const auto outcome = service.start(request, key);
            const auto* started = std::get_if<Started>(&outcome);
            if (started == nullptr) {
                return QString();
            }
            const QString id = started->download.jobId;
            const bool done = QTest::qWaitFor(
                [&] {
                    const auto record = service.find(id);
                    return record.has_value() && record->status == Status::Done;
                },
                8000);
            return done ? id : QString();
        };
        TestHttpSource theirSource;
        QVERIFY(theirSource.listen());
        theirSource.body = QByteArray(50'000, 'o');
        StartRequest theirs;
        theirs.media.videoId = u"tt2"_s;
        theirs.media.itemId = u"movie:tt2"_s;
        theirs.media.mediaType = u"movie"_s;
        theirs.media.title = u"Their Film"_s;
        theirs.media.filename = u"Their.Film.mkv"_s;
        theirs.source.url = theirSource.url();
        service.setActiveAccount(u"someone-else"_s);
        const QString theirJob = finish(theirs, u"someone-else"_s);
        service.setActiveAccount(earlierKey());
        QVERIFY(!theirJob.isEmpty());
        QVERIFY(downloads.fileOf(theirJob).isEmpty());
        QVERIFY(downloads.subjectOf(theirJob).isEmpty());
        QVERIFY(downloads.subtitleOf(theirJob).isEmpty());
        QVERIFY(downloads.savedSourceOf(u"tt2"_s).isEmpty());
        QVERIFY(!downloads.fileOf(jobId).isEmpty());

        // A title whose details cannot be had (offline here) is asked for
        // once, not again on every progress tick of the transfer.
        TestHttpSource slowSource;
        QVERIFY(slowSource.listen());
        slowSource.body = QByteArray(400'000, 's');
        slowSource.chunk = 8'000;
        slowSource.tickMs = 20;
        StartRequest slowFilm;
        slowFilm.media.videoId = u"tt3"_s;
        slowFilm.media.itemId = u"movie:tt3"_s;
        slowFilm.media.metaId = u"tt3"_s;
        slowFilm.media.mediaType = u"movie"_s;
        slowFilm.media.title = u"Slow Film"_s;
        slowFilm.media.filename = u"Slow.Film.mkv"_s;
        slowFilm.source.url = slowSource.url();
        const auto asksForIt = [](const halo::core::HttpRequest& request) {
            return request.url.toString().contains(u"tt3"_s);
        };
        QVERIFY(!finish(slowFilm, earlierKey()).isEmpty());
        QTRY_VERIFY(std::ranges::any_of(transport->requests, asksForIt));
        QCOMPARE(std::ranges::count_if(transport->requests, asksForIt), 1);
    }

    // The account is asked for again until the server answers.
    void theAccountIsAskedForAgainWhenTheServerComesBack() {
        const auto transport = std::make_shared<FakeTransport>();
        bool online = false;
        transport->fallback = [&online](const halo::core::HttpRequest& request) {
            if (!online) {
                return FakeTransport::networkFailure();
            }
            return isMe(request) ? meAnswer() : FakeTransport::text(404, {});
        };
        auto sessions = manager(transport);
        QVERIFY(restore(*sessions));
        AppSession app(*sessions);
        app.loadAccount();
        QTRY_VERIFY(std::ranges::any_of(transport->requests, isMe));
        online = true;
        QTRY_COMPARE_WITH_TIMEOUT(sessions->accountId(), kAccount, 8000);
        QCOMPARE(sessions->downloadOwner(), earlierKey());
    }

    // A server that answers, but not with an account, answers the same way
    // the next time: it is not asked again and again.
    void anAnswerThatWillNotChangeIsNotAskedForAgain() {
        const auto transport = std::make_shared<FakeTransport>();
        transport->fallback = [](const halo::core::HttpRequest&) {
            return FakeTransport::text(404, {});
        };
        auto sessions = manager(transport);
        QVERIFY(restore(*sessions));
        AppSession app(*sessions);
        app.loadAccount();
        QTRY_VERIFY(std::ranges::any_of(transport->requests, isMe));
        // Past the first wait before asking again.
        QTest::qWait(5'500);
        QCOMPARE(std::ranges::count_if(transport->requests, isMe), 1);
    }
};

QTEST_GUILESS_MAIN(OfflineDownloadsTest)
#include "tst_offline_downloads.moc"
