#include "art/CachedNetworkFactory.h"
#include "art/HeroLogoJudge.h"
#include "auth/AppSession.h"
#include "auth/DesktopUrlOpener.h"
#include "auth/ServerAddress.h"
#include "auth/SessionManager.h"
#include "auth/SignInController.h"
#include "diagnostics/AuthSmoke.h"
#include "diagnostics/CrashLog.h"
#include "diagnostics/SelfTest.h"
#include "downloads/DefaultFolder.h"
#include "downloads/DownloadService.h"
#include "icons/IconImageProvider.h"
#include "instance/Activation.h"
#include "instance/InstanceGuard.h"
#include "layout/VideoMargin.h"
#include "models/AppData.h"
#include "models/AppVolume.h"
#include "models/CatalogPager.h"
#include "models/DetailModel.h"
#include "models/DownloadsModel.h"
#include "models/HistoryModel.h"
#include "models/HomeModel.h"
#include "models/LibraryModel.h"
#include "models/NextEpisode.h"
#include "models/PersonModel.h"
#include "models/PlaybackSession.h"
#include "models/PlayerTracks.h"
#include "models/PresenceBridge.h"
#include "models/ScreenAwake.h"
#include "models/ScrubPreview.h"
#include "models/SearchModel.h"
#include "models/SettingsModel.h"
#include "models/SourcesModel.h"
#include "mpv/MpvPlayer.h"
#include "navigation/Navigator.h"
#include "net/NetworkTransport.h"
#include "process/ProcessHardening.h"
#include "process/SleepInhibitor.h"
#include "protect/DataProtectorFactory.h"
#include "secrets/SecretStore.h"
#include "subtitles/SubtitleMemory.h"
#include "sync/LocalPrefs.h"
#include "theme/Fonts.h"
#include "theme/ThemeContext.h"
#include "window/WindowPair.h"

#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QFile>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QStyleHints>
#include <QTimer>

#include <chrono>
#include <cstdio>
#include <memory>
#include <optional>
#include <utility>

namespace {

// With no media given, play mpv's own generated test pattern so the app is
// self-contained and needs no file on disk.
constexpr auto kDefaultMedia = "av://lavfi:testsrc2=size=1280x720:rate=30";
constexpr int kSecretsQuitWaitMilliseconds = 2000;
constexpr QSize kInitialSize{1280, 720};

/// The window's first client size: `WxH` when a check run names one and it
/// is sensible, the usual size otherwise.
QSize initialSizeFrom(const QString& text) {
    constexpr int kSmallest = 320;
    constexpr int kLargest = 8192;
    const QStringList parts = text.split(u'x');
    if (parts.size() != 2) {
        return kInitialSize;
    }
    bool widthOk = false;
    bool heightOk = false;
    const int width = parts[0].toInt(&widthOk);
    const int height = parts[1].toInt(&heightOk);
    if (!widthOk || !heightOk || width < kSmallest || height < kSmallest || width > kLargest ||
        height > kLargest) {
        return kInitialSize;
    }
    return {width, height};
}

/// Keeps the picture clear of the app-drawn title bar while windowed.
void applyVideoMargin(halo::mpv::MpvPlayer& player, const halo::platform::WindowPair& pair,
                      double devicePixelRatio) {
    const bool reserve = pair.drawsTitleBar() && !pair.fullscreen();
    const double ratio =
        halo::player::topMarginRatio(reserve, pair.videoAreaPixelSize().height(), devicePixelRatio);
    static_cast<void>(
        player.setPropertyString("video-margin-ratio-top", QByteArray::number(ratio, 'f', 6)));
}

/// The name settings, the saved session and app data are kept under:
/// `HaloPreview` for the person's own runs, `HaloPreview-check` for check
/// runs, and `HaloPreview-<name>` when HALO_PROFILE names one (letters,
/// digits and dashes, at most 32; anything else is ignored).
QString profileNameFor(const QString& requested, bool scripted) {
    static const QRegularExpression valid(QStringLiteral("^[A-Za-z0-9-]{1,32}$"));
    if (valid.match(requested).hasMatch()) {
        return QStringLiteral("HaloPreview-") + requested;
    }
    return scripted ? QStringLiteral("HaloPreview-check") : QStringLiteral("HaloPreview");
}

}  // namespace

namespace {

/// The file `HALO_LOG` names, when it names one: the application has no
/// console on Windows, so this is how a run's messages are read.
QFile*& logFile() {
    static QFile* file = nullptr;
    return file;
}

void writeLog(QtMsgType, const QMessageLogContext&, const QString& message) {
    if (QFile* const file = logFile()) {
        file->write(message.toUtf8() + QByteArrayLiteral("\n"));
        file->flush();
    }
}

void openLog() {
    const QString path = qEnvironmentVariable("HALO_LOG");
    if (path.isEmpty()) {
        return;
    }
    auto* const file = new QFile(path);  // NOLINT(cppcoreguidelines-owning-memory)
    if (!file->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        delete file;  // NOLINT(cppcoreguidelines-owning-memory)
        return;
    }
    logFile() = file;
    qInstallMessageHandler(writeLog);
}

}  // namespace

int main(int argc, char* argv[]) {
    // First, before any window exists: a hook DLL loads the first time this
    // process handles window messages.
    const std::optional<QString> hardeningFailure = halo::platform::refuseExtensionPoints();
    openLog();
    if (hardeningFailure.has_value()) {
        qWarning().noquote() << *hardeningFailure;
    }
    // The threaded render loop stalls the GUI thread's timers and animations
    // while the interface window sits over the video window (QML `Timer`
    // never fires, `Behavior`s never move), so the basic loop is used: the
    // video is drawn by mpv in its own window and does not depend on it.
    if (!qEnvironmentVariableIsSet("QSG_RENDER_LOOP")) {
        qputenv("QSG_RENDER_LOOP", "basic");
    }
#if defined(Q_OS_LINUX)
    // The interface window has to sit exactly over the video window, and mpv
    // has to embed into a window id. Wayland allows neither; X11 does.
    if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM")) {
        qputenv("QT_QPA_PLATFORM", "xcb");
        // mpv probes Wayland contexts first when it sees the variable, and
        // when one is turned down (a software renderer) its fall-back to X11
        // asserts. The window it embeds into is an X11 one.
        qunsetenv("WAYLAND_DISPLAY");
    }
#endif
    // The interface window is see-through wherever the video should show.
    QQuickWindow::setDefaultAlphaBuffer(true);

    const QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(QStringLiteral("HaloPreview"));
    QGuiApplication::setApplicationDisplayName(QStringLiteral("Halo Preview"));
    QGuiApplication::setApplicationVersion(QStringLiteral(HALO_APP_VERSION));
    // Closing is decided by the window pair, not by whichever window Qt
    // happens to see closing last.
    QGuiApplication::setQuitOnLastWindowClosed(false);

    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addPositionalArgument(QStringLiteral("media"), QStringLiteral("File or URL to play."));
    const QCommandLineOption selfTest(
        QStringLiteral("selftest"),
        QStringLiteral("Run the scripted checks, write results into <dir> and exit."),
        QStringLiteral("dir"));
    const QCommandLineOption pacing(
        QStringLiteral("pacing"),
        QStringLiteral("Play for <seconds>, write frame timing counters into the --selftest "
                       "directory and exit."),
        QStringLiteral("seconds"));
    const QCommandLineOption subtitle(
        QStringLiteral("sub"),
        QStringLiteral("An external subtitle file for the self-test to load while playing."),
        QStringLiteral("file"));
    const QCommandLineOption gallery(
        QStringLiteral("gallery"), QStringLiteral("Show the control gallery instead of the app."));
    const QCommandLineOption themeChoice(
        QStringLiteral("theme"),
        QStringLiteral("Start in this theme: light, dark or system (default: the last choice)."),
        QStringLiteral("name"));
    const QCommandLineOption playerMode(
        QStringLiteral("player"),
        QStringLiteral("Play a file in the player alone, without signing in (for video checks)."));
    const QCommandLineOption snapshot(
        QStringLiteral("snapshot"),
        QStringLiteral("Save a picture of the interface window to <file> after a while and exit."),
        QStringLiteral("file"));
    const QCommandLineOption snapshotAfter(
        QStringLiteral("snapshot-after"),
        QStringLiteral("Milliseconds to wait before the --snapshot picture (default 4000)."),
        QStringLiteral("ms"), QStringLiteral("4000"));
    const QCommandLineOption smoke(
        QStringLiteral("smoke"),
        QStringLiteral("Check signing in against the server, one phase per launch: signin, "
                       "restore, signout or none."),
        QStringLiteral("phase"));
    const QCommandLineOption openTitle(
        QStringLiteral("open"),
        QStringLiteral("Open the title page of <type:id>, or a section by name, once signed in "
                       "(for checks)."),
        QStringLiteral("title"));
    const QCommandLineOption searchFor(
        QStringLiteral("search"),
        QStringLiteral("Open Search with <text> typed in, once signed in (for checks)."),
        QStringLiteral("text"));
    const QCommandLineOption systemMenuCheck(
        QStringLiteral("system-menu-after"),
        QStringLiteral(
            "Open the title bar's system menu <ms> after the window shows (for checks)."),
        QStringLiteral("ms"));
    const QCommandLineOption openSheet(
        QStringLiteral("open-sheet"),
        QStringLiteral(
            "Open the sources sheet for <type,videoId,title> once signed in (for checks)."),
        QStringLiteral("subject"));
    const QCommandLineOption checkAction(
        QStringLiteral("check"),
        QStringLiteral("Show a state no other check run reaches, for a --snapshot: delete-all, "
                       "title-menu, controls, sheet-filter-hd, or soak (tours the pages over and over)."),
        QStringLiteral("action"));
    const QCommandLineOption windowSize(
        QStringLiteral("size"),
        QStringLiteral("Open the window with a client area of <WxH> (for checks)."),
        QStringLiteral("WxH"));
    const QCommandLineOption autoplay(
        QStringLiteral("autoplay"),
        QStringLiteral("With --open-sheet: play its first source as soon as the list is in."));
    parser.addOptions({checkAction, windowSize, autoplay, searchFor, systemMenuCheck, openSheet, openTitle, smoke, selfTest,
                       pacing, subtitle, gallery, themeChoice, playerMode, snapshot,
                       snapshotAfter});
    parser.process(app);

    // Check runs (scripted flags) never touch the person's own profile: their
    // settings, saved session and app data go under a separate name, so a
    // test sign-in can never be what a normal launch restores.
    // HALO_PROFILE names another profile for any run.
    const bool scripted = parser.isSet(smoke) || parser.isSet(selfTest) || parser.isSet(snapshot) ||
                          parser.isSet(gallery) || parser.isSet(playerMode) ||
                          parser.isSet(searchFor) || parser.isSet(openSheet) ||
                          parser.isSet(openTitle) || parser.isSet(checkAction);
    const QString profileName = profileNameFor(qEnvironmentVariable("HALO_PROFILE"), scripted);
    QGuiApplication::setApplicationName(profileName);

    // What fails leaves a line in crash.log, in the app's log folder.
    static halo::core::CrashLog* crashLog = nullptr;
    // NOLINTNEXTLINE(cppcoreguidelines-owning-memory): it must outlive every handler, to process
    // end.
    crashLog = new halo::core::CrashLog(
        QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) +
        QStringLiteral("/logs"));
    halo::platform::installCrashRecorder([](const QString& message) { crashLog->record(message); });
    static QtMessageHandler previousHandler = nullptr;
    previousHandler = qInstallMessageHandler(
        [](QtMsgType type, const QMessageLogContext& context, const QString& message) {
            if (type == QtFatalMsg) {
                crashLog->record(QStringLiteral("fatal: %1 (%2:%3)")
                                     .arg(message, QString::fromUtf8(context.file))
                                     .arg(context.line));
            }
            if (previousHandler != nullptr) {
                previousHandler(type, context, message);
                return;
            }
            std::fprintf(stderr, "%s\n", qPrintable(message));
        });

    // One Halo Preview at a time: a second launch brings the first forward
    // and ends. Check runs (scripted flags) never take part.
    const QString instanceName = QStringLiteral("halo-preview-desktop-instance");
    halo::platform::InstanceGuard instanceGuard(instanceName);
    std::optional<halo::platform::ActivationServer> activation;
    if (!scripted) {
        const auto claim = instanceGuard.claim();
        if (claim == halo::platform::InstanceGuard::Claim::HeldElsewhere) {
            static_cast<void>(halo::platform::ActivationServer::notify(instanceName));
            return 0;
        }
        if (claim == halo::platform::InstanceGuard::Claim::Owned) {
            activation.emplace(instanceName);
            static_cast<void>(activation->listen());
        }
    }

    // Order matters for teardown: the engine (interface window) goes first,
    // then mpv, and the host window mpv painted into goes last.
    const std::unique_ptr<halo::platform::WindowPair> pair = halo::platform::createWindowPair(
        QGuiApplication::applicationDisplayName(), initialSizeFrom(parser.value(windowSize)));
    // HALO_VIDEO=item draws the video as an item in the interface window
    // (mpv's render API) instead of mpv painting the host window.
    const bool videoItem = qEnvironmentVariable("HALO_VIDEO") == QStringLiteral("item");
    halo::mpv::MpvPlayer player(videoItem ? halo::mpv::MpvPlayer::Output::RenderApi
                                          : halo::mpv::MpvPlayer::Output::HostWindow,
                                pair->hostWindowId());
    // Check runs play test pictures and tones: they start muted, so running
    // them never makes a sound. A normal launch keeps its own volume.
    if (scripted || parser.isSet(autoplay)) {
        player.setMuted(true);
    }
    if (!player.available()) {
        qCritical().noquote() << player.errorText();
        return 1;
    }

    halo::app::Navigator navigator;

    // The server this build signs in to: compiled in, and overridable at run
    // time by the environment to point a run at the fixture server.
    const QString serverText = qEnvironmentVariableIsSet("HALO_SERVER_URL")
                                   ? qEnvironmentVariable("HALO_SERVER_URL")
                                   : QStringLiteral(HALO_BUILT_IN_SERVER_URL);
    const auto serverUrl = halo::core::parseServerUrl(serverText);
    const bool needsServer = !parser.isSet(gallery) && !parser.isSet(playerMode);
    if (!serverUrl && needsServer) {
        qCritical().noquote()
            << "HALO_SERVER_URL is not a usable server address (an https URL, or http for a "
               "server on this PC). Set it at build time with -DHALO_SERVER_URL=... or in the "
               "environment.";
        return 2;
    }

    QSettings settings(QSettings::IniFormat, QSettings::UserScope, profileName, profileName);

    // The theme: the person's last choice (dark until they make one), unless
    // this run names one. Later changes are kept for the next start.
    using ThemeChoice = halo::app::ThemeContext::Choice;
    halo::core::LocalPrefs prefs(settings);
    halo::app::ThemeContext theme(*QGuiApplication::styleHints(), halo::app::loadFontFamilies());
    const QString themeName = parser.value(themeChoice);
    if (themeName == QLatin1StringView("light")) {
        theme.setChoice(ThemeChoice::Light);
    } else if (themeName == QLatin1StringView("dark")) {
        theme.setChoice(ThemeChoice::Dark);
    } else if (themeName == QLatin1StringView("system")) {
        theme.setChoice(ThemeChoice::System);
    } else {
        switch (prefs.theme()) {
        case halo::core::ThemeChoice::System:
            theme.setChoice(ThemeChoice::System);
            break;
        case halo::core::ThemeChoice::Light:
            theme.setChoice(ThemeChoice::Light);
            break;
        case halo::core::ThemeChoice::Dark:
            theme.setChoice(ThemeChoice::Dark);
            break;
        }
        // Only a person's own choice is kept: the checks switch themes too.
        const bool checkRun =
            parser.isSet(gallery) || parser.isSet(selfTest) || parser.isSet(smoke);
        if (!checkRun) {
            QObject::connect(&theme, &halo::app::ThemeContext::choiceChanged, &prefs,
                             [&theme, &prefs] {
                                 switch (theme.choice()) {
                                 case ThemeChoice::System:
                                     prefs.setTheme(halo::core::ThemeChoice::System);
                                     break;
                                 case ThemeChoice::Light:
                                     prefs.setTheme(halo::core::ThemeChoice::Light);
                                     break;
                                 case ThemeChoice::Dark:
                                     prefs.setTheme(halo::core::ThemeChoice::Dark);
                                     break;
                                 }
                             });
        }
    }

    const auto transport = std::make_shared<halo::core::NetworkTransport>();
    const auto secrets = std::make_shared<halo::core::KeychainSecretStore>(profileName);
    // A session just forgotten must not be left behind by a request to the
    // credential service that had not finished when the window closed.
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &app,
                     [secrets] { secrets->waitUntilIdle(kSecretsQuitWaitMilliseconds); });
    halo::app::DesktopUrlOpener opener;
    halo::core::SessionManager sessions(
        {serverUrl.value_or(QString()), transport, secrets, &opener, {}});
    halo::app::AppSession appSession(sessions);
    halo::app::AppData appData(sessions, settings);
    halo::app::HomeModel homeModel(appData);
    halo::app::DetailModel detailModel(appData);
    halo::app::CatalogPager catalogPager(appData);
    // Downloads: the engine keeps its index and sealed requests in the app's
    // data folder and the videos in the person's Videos folder.
    const auto protector = halo::platform::createDataProtector();
    halo::core::downloads::DownloadEngine::Options downloadOptions;
    downloadOptions.dataDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    const QString defaultFolder =
        qEnvironmentVariableIsSet("HALO_DOWNLOADS")
            ? qEnvironmentVariable("HALO_DOWNLOADS")
            : halo::core::downloads::chooseDefaultFolder(
                  QStandardPaths::writableLocation(QStandardPaths::MoviesLocation),
                  QStandardPaths::writableLocation(QStandardPaths::HomeLocation),
                  halo::core::downloads::cloudRootsFromEnvironment(),
                  QStringLiteral("Halo Preview"), QStringLiteral("Halo Preview Downloads"));
    // The folder the person chose last, and the ones they used before it.
    downloadOptions.downloadRoot =
        qEnvironmentVariableIsSet("HALO_DOWNLOADS")
            ? defaultFolder
            : settings.value(QStringLiteral("downloads/folder"), defaultFolder).toString();
    downloadOptions.formerRoots = settings.value(QStringLiteral("downloads/former")).toStringList();
    downloadOptions.protector = protector.get();
    halo::core::downloads::DownloadService downloadEngine(downloadOptions);
    halo::app::DownloadsModel downloadsModel(downloadEngine, appData);
    halo::app::LibraryModel libraryModel(appData);
    halo::app::HistoryModel historyModel(appData);
    halo::app::SearchModel searchModel(appData, settings);
    halo::app::PersonModel personModel(appData);
    halo::app::SettingsModel settingsModel(appData, appSession, prefs, downloadEngine, settings);
    halo::app::PlaybackSession playback(appData, player);
    halo::core::SubtitleMemory subtitleMemory(settings);
    halo::app::PlayerTracks tracks(appData, player, subtitleMemory);
    QObject::connect(&playback, &halo::app::PlaybackSession::started, &tracks,
                     &halo::app::PlayerTracks::loadExternal);
    halo::app::SourcesModel sourcesModel(appData, prefs);
    // The title page's "Ways to watch" asks for the same list, apart from the sheet.
    halo::app::SourcesModel availabilityModel(appData, prefs);
    halo::app::NextEpisode nextEpisode(appData, playback, sourcesModel, player);
    halo::app::PresenceBridge presence(prefs, playback, player);
    halo::app::AppVolume appVolume(player);
    // The fill choice is kept between runs.
    player.setFill(prefs.fillPicture());
    QObject::connect(&player, &halo::mpv::MpvPlayer::fillChanged, &player,
                     [&player, &prefs] { prefs.setFillPicture(player.fill()); });
    halo::app::ScrubPreview scrubPreview(halo::mpv::MpvApi::shared());
    halo::app::HeroLogoJudge heroLogo;
    QObject::connect(
        &playback, &halo::app::PlaybackSession::started, &scrubPreview,
        [&scrubPreview](const QString&, const QString&, const QString& url, const QString&,
                        const QStringList& headerLines) { scrubPreview.open(url, headerLines); });
    QObject::connect(&playback, &halo::app::PlaybackSession::changed, &scrubPreview,
                     [&scrubPreview, &playback] {
                         if (!playback.active()) {
                             scrubPreview.close();
                         }
                     });
    const auto sleepInhibitor = halo::platform::createSleepInhibitor();
    halo::app::ScreenAwake screenAwake(playback, player, *sleepInhibitor);
    halo::app::SignInController signIn(appSession, transport, opener, settings);

    // Posters and backdrops are kept on disk, so the next visit (and the next
    // launch) draws them without asking the network again.
    halo::app::CachedNetworkFactory imageCache(
        QStandardPaths::writableLocation(QStandardPaths::CacheLocation) +
        QStringLiteral("/images"));
    QQmlApplicationEngine engine;
    engine.setNetworkAccessManagerFactory(&imageCache);
    // The engine owns its image providers.
    engine.addImageProvider(
        QString::fromLatin1(halo::app::IconImageProvider::kProviderId),
        new halo::app::IconImageProvider);  // NOLINT(cppcoreguidelines-owning-memory)
    engine.addImageProvider(QString::fromLatin1(halo::app::ScrubImageProvider::kProviderId),
                            new halo::app::ScrubImageProvider(
                                scrubPreview.store()));  // NOLINT(cppcoreguidelines-owning-memory)
    engine.setInitialProperties({
        {QStringLiteral("player"), QVariant::fromValue(&player)},
        {QStringLiteral("windowFrame"), QVariant::fromValue(pair.get())},
        {QStringLiteral("theme"), QVariant::fromValue(&theme)},
        {QStringLiteral("navigator"), QVariant::fromValue(&navigator)},
        {QStringLiteral("session"), QVariant::fromValue(&appSession)},
        {QStringLiteral("signIn"), QVariant::fromValue(&signIn)},
        {QStringLiteral("home"), QVariant::fromValue(&homeModel)},
        {QStringLiteral("detail"), QVariant::fromValue(&detailModel)},
        {QStringLiteral("catalogPager"), QVariant::fromValue(&catalogPager)},
        {QStringLiteral("playback"), QVariant::fromValue(&playback)},
        {QStringLiteral("downloads"), QVariant::fromValue(&downloadsModel)},
        {QStringLiteral("library"), QVariant::fromValue(&libraryModel)},
        {QStringLiteral("history"), QVariant::fromValue(&historyModel)},
        {QStringLiteral("search"), QVariant::fromValue(&searchModel)},
        {QStringLiteral("person"), QVariant::fromValue(&personModel)},
        {QStringLiteral("appVolume"), QVariant::fromValue(&appVolume)},
        {QStringLiteral("scrubPreview"), QVariant::fromValue(&scrubPreview)},
        {QStringLiteral("heroLogo"), QVariant::fromValue(&heroLogo)},
        {QStringLiteral("settingsModel"), QVariant::fromValue(&settingsModel)},
        {QStringLiteral("tracks"), QVariant::fromValue(&tracks)},
        {QStringLiteral("sources"), QVariant::fromValue(&sourcesModel)},
        {QStringLiteral("availability"), QVariant::fromValue(&availabilityModel)},
        {QStringLiteral("playerMode"), parser.isSet(playerMode)},
        {QStringLiteral("gallery"), parser.isSet(gallery)},
        {QStringLiteral("videoItem"), videoItem},
        {QStringLiteral("checkAction"), parser.value(checkAction)},
    });
    engine.loadFromModule("Halo.Ui", "Main");
    auto* const interfaceWindow =
        engine.rootObjects().isEmpty()
            ? nullptr
            : qobject_cast<QQuickWindow*>(engine.rootObjects().constFirst());
    if (interfaceWindow == nullptr) {
        qCritical("Main.qml did not produce a window");
        return 1;
    }

    pair->attachInterface(*interfaceWindow);
    if (parser.isSet(systemMenuCheck)) {
        QTimer::singleShot(parser.value(systemMenuCheck).toInt(), pair.get(),
                           [&pair] { pair->showSystemMenu(); });
    }
    if (activation.has_value()) {
        // A second launch asks this one to come forward.
        QObject::connect(&*activation, &halo::platform::ActivationServer::activationRequested,
                         interfaceWindow, [&pair, interfaceWindow] {
                             pair->show();
                             interfaceWindow->raise();
                             interfaceWindow->requestActivate();
                         });
    }
    const auto updateMargin = [&player, &pair, interfaceWindow, videoItem] {
        // The item is laid out clear of the title bar like any other item.
        if (videoItem) {
            return;
        }
        applyVideoMargin(player, *pair, interfaceWindow->effectiveDevicePixelRatio());
    };
    QObject::connect(pair.get(), &halo::platform::WindowPair::videoAreaChanged, &player,
                     updateMargin);
    QObject::connect(pair.get(), &halo::platform::WindowPair::stateChanged, &player, updateMargin);
    QObject::connect(pair.get(), &halo::platform::WindowPair::closeRequested, &app,
                     &QCoreApplication::quit, Qt::QueuedConnection);

    // Both windows stay hidden until the first page is in place: the title
    // bar and its buttons are part of the page, so an earlier window would be
    // an empty rectangle with nothing to move or close it by. A page that
    // never reports in still gets a window after the fallback, so the app
    // can never start invisible.
    // Check runs open past the edge of the desktop without taking focus, so
    // they never cover what the person is doing. The exceptions show on the
    // desktop: the self-test moves and resizes the windows there, and a run
    // that plays video and takes a picture (`--player`, `--autoplay`)
    // crashed inside Qt's Windows platform when its pair was off-screen
    // (smoke runs that play without a picture do not).
    const bool offScreen = scripted && !parser.isSet(selfTest) && !parser.isSet(playerMode) &&
                           !parser.isSet(autoplay);
    bool revealed = false;
    const auto reveal = [&revealed, &pair, updateMargin, offScreen] {
        if (std::exchange(revealed, true)) {
            return;
        }
        if (offScreen) {
            pair->showOffScreen();
        } else {
            pair->show();
        }
        updateMargin();
    };
    QTimer revealFallback;
    revealFallback.setSingleShot(true);
    QObject::connect(&revealFallback, &QTimer::timeout, interfaceWindow, reveal);
    if (interfaceWindow->property("pageReady").toBool()) {
        reveal();
    } else {
        // NOLINTNEXTLINE(readability-magic-numbers)
        revealFallback.start(std::chrono::seconds(4));
        // The page's own property: there is no C++ signal to name.
        QObject::connect(interfaceWindow, SIGNAL(pageReadyChanged()), &revealFallback,
                         SLOT(stop()));
        QObject::connect(interfaceWindow, SIGNAL(pageReadyChanged()), &revealFallback,
                         SIGNAL(timeout()));
    }

    const QStringList positional = parser.positionalArguments();
    if (parser.isSet(openSheet)) {
        const QStringList parts = parser.value(openSheet).split(u',');
        if (parts.size() == 3) {
            navigator.openSheet({{QStringLiteral("type"), parts[0]},
                                 {QStringLiteral("videoId"), parts[1]},
                                 {QStringLiteral("title"), parts[2]},
                                 {QStringLiteral("runtimeMinutes"), 148}});
        }
    }
    if (parser.isSet(autoplay)) {
        QObject::connect(&sourcesModel, &halo::app::SourcesModel::changed, &sourcesModel, [&] {
            if (sourcesModel.loading() || sourcesModel.entries().isEmpty() || playback.active()) {
                return;
            }
            playback.start(sourcesModel.subject(), sourcesModel.entries().first().toMap());
            navigator.closeSheet();
            navigator.push({{QStringLiteral("name"), QStringLiteral("player")}});
        });
    }
    if (parser.isSet(openTitle)) {
        const QStringList parts = parser.value(openTitle).split(u':');
        if (parts.size() == 2 && parts[0] == QStringLiteral("person")) {
            navigator.push({{QStringLiteral("name"), QStringLiteral("person")},
                            {QStringLiteral("tmdbId"), parts[1].toLongLong()}});
        } else if (parts.size() == 2) {
            navigator.push({{QStringLiteral("name"), QStringLiteral("detail")},
                            {QStringLiteral("type"), parts[0]},
                            {QStringLiteral("id"), parts[1]}});
        } else if (parts.size() == 1) {
            // A bare word names a section: library, history, downloads.
            navigator.setRoot(parts[0]);
        }
    }
    if (parser.isSet(searchFor)) {
        navigator.setRoot(QStringLiteral("search"));
        searchModel.submit(parser.value(searchFor));
    }
    if (needsServer) {
        appSession.restore();
        signIn.discover();
    }
    if (parser.isSet(playerMode)) {
        player.loadFile(positional.isEmpty() ? QString::fromLatin1(kDefaultMedia)
                                             : positional.constFirst());
    }

    // Declared last, so it is gone before the windows and the player it drives.
    std::optional<halo::diagnostics::SelfTest> selfTestRun;
    if (parser.isSet(selfTest)) {
        halo::diagnostics::SelfTest::Options options;
        options.outputDir = parser.value(selfTest);
        options.subtitleFile = parser.value(subtitle);
        options.pacingSeconds = parser.value(pacing).toInt();
        options.gallery = parser.isSet(gallery);
        selfTestRun.emplace(*interfaceWindow, *pair, player, theme, std::move(options));
    }

    std::optional<halo::diagnostics::AuthSmoke> authSmoke;
    if (parser.isSet(smoke)) {
        authSmoke.emplace(parser.value(smoke), appSession, signIn,
                          halo::diagnostics::AuthSmoke::Pages{
                              &homeModel, &detailModel, &sourcesModel, &catalogPager, &playback,
                              &appData, &downloadsModel, &libraryModel, &historyModel, &searchModel,
                              &settingsModel, &tracks, &appVolume, &scrubPreview, &player});
    }
    if (parser.isSet(snapshot)) {
        QTimer::singleShot(parser.value(snapshotAfter).toInt(), &app, [&] {
            const bool saved = interfaceWindow->grabWindow().save(parser.value(snapshot));
            QCoreApplication::exit(saved ? 0 : 1);
        });
    }

    const int exitCode = QGuiApplication::exec();
    // What Discord shows is taken down before the program goes.
    presence.shutdown();
    return exitCode;
}
