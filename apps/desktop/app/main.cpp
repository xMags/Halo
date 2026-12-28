#include "art/ArtworkImageProvider.h"
#include "art/CachedNetworkFactory.h"
#include "art/HeroLogoJudge.h"
#include "art/SidecarPictures.h"
#include "art/LocalPictures.h"
#include "auth/AccountPicture.h"
#include "auth/AppSession.h"
#include "auth/DeviceDataMove.h"
#include "auth/DesktopUrlOpener.h"
#include "auth/ServerAddress.h"
#include "auth/SessionManager.h"
#include "device/DeviceMode.h"
#include "device/TmdbKeyStore.h"
#include "auth/SignInController.h"
#include "diagnostics/AuthSmoke.h"
#include "diagnostics/CrashLog.h"
#include "diagnostics/DisplayReport.h"
#include "diagnostics/PlaybackStats.h"
#include "diagnostics/SelfTest.h"
#include "diagnostics/WindowPicture.h"
#include "downloads/Containment.h"
#include "downloads/DefaultFolder.h"
#include "downloads/DownloadService.h"
#include "icons/IconImageProvider.h"
#include "instance/Activation.h"
#include "instance/InstanceGuard.h"
#include "models/AppData.h"
#include "models/AppVolume.h"
#include "models/CatalogPager.h"
#include "models/DetailModel.h"
#include "models/DownloadAttentionPresenter.h"
#include "models/DownloadsModel.h"
#include "models/HistoryModel.h"
#include "models/HomeModel.h"
#include "models/LibraryModel.h"
#include "models/LineSpeedMeter.h"
#include "models/NextEpisode.h"
#include "models/PersonModel.h"
#include "models/PlaybackSession.h"
#include "models/PlayerChapters.h"
#include "models/PlayerTracks.h"
#include "models/PresenceBridge.h"
#include "models/ScreenAwake.h"
#include "models/ScrubPreview.h"
#include "models/SearchModel.h"
#include "models/SettingsModel.h"
#include "models/TmdbKeyModel.h"
#include "models/SourcesModel.h"
#include "mpv/DecoderMemory.h"
#include "mpv/MpvPlayer.h"
#include "navigation/LinkOpener.h"
#include "navigation/Navigator.h"
#include "net/NetworkTransport.h"
#include "process/ProcessHardening.h"
#include "process/SleepInhibitor.h"
#include "protect/DataProtectorFactory.h"
#include "secrets/PiecedSecretStore.h"
#include "secrets/SecretStore.h"
#include "subtitles/SubtitleMemory.h"
#include "sync/LocalPrefs.h"
#include "theme/Fonts.h"
#include "theme/ThemeContext.h"
#include "update/AppImageEntry.h"
#include "update/LinkScheme.h"
#include "update/OldAppData.h"
#include "update/OldAppNotice.h"
#include "update/OldInstall.h"
#include "update/UpdateController.h"
#include "update/Updater.h"
#include "attention/AttentionSurface.h"
#include "window/AppWindow.h"
#include "window/InitialWindowSize.h"
#include "window/TextFocusRelease.h"

#include <QByteArray>
#include <QDateTime>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QRegularExpression>
#include <QScreen>
#include <QSettings>
#include <QStandardPaths>
#include <QStringList>
#include <QStyleHints>
#include <QTimer>

#include <chrono>
#include <clocale>
#include <cstdio>
#include <memory>
#include <optional>
#include <utility>

namespace {

// With no media given, play mpv's own generated test pattern so the app is
// self-contained and needs no file on disk.
constexpr auto kDefaultMedia = "av://lavfi:testsrc2=size=1280x720:rate=30";
constexpr int kSecretsQuitWaitMilliseconds = 2000;
constexpr auto kPlayerQuitTimeout = std::chrono::seconds(2);
constexpr QSize kInitialSize{1280, 720};

/// A check run's first client size: `WxH` when it names one and it is
/// sensible, the fixed check size otherwise.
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

/// The name settings, the saved session and app data are kept under:
/// `Halo` for the person's own runs, `Halo-check` for check runs, and
/// `Halo-<name>` when HALO_PROFILE names one (letters,
/// digits and dashes, at most 32; anything else is ignored).
QString profileNameFor(const QString& requested, bool scripted) {
    static const QRegularExpression valid(QStringLiteral("^[A-Za-z0-9-]{1,32}\\z"));
    if (valid.match(requested).hasMatch()) {
        return QStringLiteral("Halo-") + requested;
    }
    return scripted ? QStringLiteral("Halo-check") : QStringLiteral("Halo");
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
    // The installer's start-up step: when it starts the app for one of its
    // hooks, the process ends here; a release downloaded earlier is applied
    // before the app starts.
    halo::platform::runInstallerHooks();
    // Qt's own render loop (threaded on Windows): the scene, the video item
    // included, renders on its own thread, so mpv's frames are drawn and
    // timed apart from the GUI thread's work.
#if defined(Q_OS_WIN)
    // The video item draws through mpv's Direct3D 11 render API on Qt
    // Quick's own device, and asks for an HDR10 swapchain: on a display with
    // Windows HDR on, video reaches it as HDR and the HDR compositor in
    // Main.qml encodes the rest of the scene to match; elsewhere Qt keeps an
    // SDR swapchain by itself.
    QQuickWindow::setGraphicsApi(QSGRendererInterface::Direct3D11);
    if (!qEnvironmentVariableIsSet("QSG_RHI_HDR")) {
        qputenv("QSG_RHI_HDR", "hdr10");
    }
#endif
#if defined(Q_OS_LINUX)
    // OpenGL: the video item draws through mpv's OpenGL render API on Qt
    // Quick's own context. Any platform plugin works (Wayland or X11): mpv
    // embeds into no window.
    QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
#endif
    // Text, text fields and editors are drawn by the system's rasteriser,
    // hinted to the pixel grid, unless they ask for outlines. Qt's default,
    // distance fields, reads soft at a fractional scale such as 125%. AppText
    // also turns ClearType's coloured edges into grayscale. Before any window
    // or text item exists.
    QQuickWindow::setTextRenderType(QQuickWindow::NativeTextRendering);
    // The publisher's folder holds the app's data (`%APPDATA%\Last Projects\Halo`,
    // `%LOCALAPPDATA%\Last Projects\Halo`): a bare `Halo` folder in the local
    // app data is where the installer puts the program, which an uninstall
    // removes.
    QGuiApplication::setOrganizationName(QStringLiteral("Last Projects"));
    QGuiApplication::setApplicationName(QStringLiteral("Halo"));
    // The launcher the desktop matches the window to, for its name and icon
    // in the dock (Linux: `LastProjects.Halo.desktop`); the same id Windows
    // files the app's notifications under.
    QGuiApplication::setDesktopFileName(QStringLiteral("LastProjects.Halo"));
    QGuiApplication::setApplicationDisplayName(QStringLiteral("Halo"));
    QGuiApplication::setApplicationVersion(QStringLiteral(HALO_APP_VERSION));
    // Closing is decided by the app window's close path (which saves the
    // playback position first), not by Qt seeing the last window close.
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
                       "restore, signout, device, devicemove or none."),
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
                       "title-menu, continue-menu, continue-remove (fixture server), controls, player-audio, player-subtitles, "
                       "player-appearance, player-speed, player-keys, sheet-filter-hd, own-server, own-server-password (the sign-in form for a server of your own, signed out), soak (tours the pages over and over) or "
                       "browse-soak (searches and opens new titles over and over)."),
        QStringLiteral("action"));
    const QCommandLineOption windowSize(
        QStringLiteral("size"),
        QStringLiteral("Open the window with a client area of <WxH> (for checks)."),
        QStringLiteral("WxH"));
    const QCommandLineOption restarted(
        QStringLiteral("restarted"),
        QStringLiteral("Wait for the Halo this one replaces to end (Halo restarting itself)."));
    const QCommandLineOption autoplay(
        QStringLiteral("autoplay"),
        QStringLiteral("With --open-sheet: play its first source as soon as the list is in."));
    const QCommandLineOption followLink(
        QStringLiteral("link"),
        QStringLiteral("Follow <link>, a halo: link another app opened."), QStringLiteral("link"));
    parser.addOptions({followLink, checkAction, windowSize, autoplay, searchFor, systemMenuCheck, openSheet, openTitle, smoke, selfTest,
                       pacing, subtitle, gallery, themeChoice, playerMode, snapshot,
                       snapshotAfter, restarted});
    // Read once before the application exists, for what must be settled by
    // then (which profile, and so which settings); `process` below reads them
    // again and answers --help and mistakes. Only the flags matter here, so
    // the local encoding of the arguments is good enough.
    QStringList earlyArguments;
    for (int index = 0; index < argc; ++index) {
        earlyArguments.append(QString::fromLocal8Bit(argv[index]));
    }
    static_cast<void>(parser.parse(earlyArguments));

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

    QSettings settings(QSettings::IniFormat, QSettings::UserScope,
                       QGuiApplication::organizationName(), profileName);
    halo::core::LocalPrefs prefs(settings);

    // The interface size chosen in Settings, as Qt's scale factor over the
    // display's: Qt fixes it when the application is made, so it is set now
    // and a change applies at the next start. A QT_SCALE_FACTOR given by
    // hand is left as it is.
    int appliedInterfaceScale = prefs.interfaceScale();
#if defined(Q_OS_LINUX)
    if (!qEnvironmentVariableIsSet("QT_SCALE_FACTOR") &&
        appliedInterfaceScale != halo::core::LocalPrefs::kDefaultInterfaceScale) {
        qputenv("QT_SCALE_FACTOR", QByteArray::number(appliedInterfaceScale / 100.0, 'f', 2));
    }
#endif

    const QGuiApplication app(argc, argv);
    // libmpv refuses to start unless numbers are read and written the C way,
    // and Qt just set the C library's locale from the system (on Linux). Set
    // it back here, after Qt and before any mpv instance or other thread exists.
    std::setlocale(LC_NUMERIC, "C");
    parser.process(app);

    // What fails leaves a line in crash.log, in the app's log folder.
    static halo::core::CrashLog* crashLog = nullptr;
    // NOLINTNEXTLINE(cppcoreguidelines-owning-memory): it must outlive every handler, to process
    // end.
    const QString logDirectory =
        QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) +
        QStringLiteral("/logs");
    crashLog = new halo::core::CrashLog(logDirectory);
    // The exception filter appends to the file itself, without creating
    // anything: the folder is made now.
    static_cast<void>(QDir().mkpath(logDirectory));
    halo::platform::installCrashRecorder([](const QString& message) { crashLog->record(message); },
                                         crashLog->path());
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

    // One Halo at a time: a second launch brings the first forward
    // and ends. Check runs (scripted flags) never take part.
    const QString instanceName = QStringLiteral("halo-desktop-instance");
    halo::platform::InstanceGuard instanceGuard(instanceName);
    std::optional<halo::platform::ActivationServer> activation;
    if (!scripted) {
        // A restart's new Halo waits for the old one to let go.
        const auto claim = instanceGuard.claim(parser.isSet(restarted)
                                                   ? halo::platform::InstanceGuard::kRestartWait
                                                   : std::chrono::milliseconds{0});
        if (claim == halo::platform::InstanceGuard::Claim::HeldElsewhere) {
            static_cast<void>(halo::platform::ActivationServer::notify(
                instanceName, parser.value(followLink)));
            return 0;
        }
        if (claim == halo::platform::InstanceGuard::Claim::Owned) {
            activation.emplace(instanceName);
            static_cast<void>(activation->listen());
        }
    }

    // Check runs open at the size they name, or the fixed check size; the
    // person's own runs at the size they last resized the window to, or the
    // default, either fitted to the screen.
    const QScreen* const screen = QGuiApplication::primaryScreen();
    const QSize startSize =
        parser.isSet(windowSize) || scripted
            ? initialSizeFrom(parser.value(windowSize))
            : halo::app::initialWindowSize(prefs.windowSize(), screen != nullptr
                                                                   ? screen->availableSize()
                                                                   : QSize());

    // Order matters for teardown: the engine (the window, and with its scene
    // the video item's mpv render context) goes before mpv itself.
    const std::unique_ptr<halo::platform::AppWindow> appWindow = halo::platform::createAppWindow(
        QGuiApplication::applicationDisplayName(), startSize);
    // The codecs this machine's hardware decoders failed on. A decoding
    // attempt the last run left open is read before anything plays: that run
    // ended while a hardware decoder was starting or running.
    halo::mpv::DecoderMemory decoderMemory(
        QStringLiteral(HALO_APP_VERSION), prefs.decoderMemory(),
        [&prefs](const QByteArray& stored) { prefs.setDecoderMemory(stored); });
    decoderMemory.recoverInterrupted(QDateTime::currentMSecsSinceEpoch());
    halo::mpv::MpvPlayer player([&prefs] { return prefs.hardwareDecoding(); }, &decoderMemory);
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

    // The theme: the person's last choice (dark until they make one), unless
    // this run names one. Later changes are kept for the next start.
    using ThemeChoice = halo::app::ThemeContext::Choice;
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
    const auto keychain = std::make_shared<halo::core::KeychainSecretStore>(profileName);
    // A session larger than one credential entry holds is kept in pieces.
    const auto secrets = std::make_shared<halo::core::PiecedSecretStore>(keychain);
    // A session just forgotten must not be left behind by a request to the
    // credential service that had not finished when the window closed.
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &app,
                     [keychain] { keychain->waitUntilIdle(kSecretsQuitWaitMilliseconds); });
    halo::app::DesktopUrlOpener opener;
    // Seals what must not sit on disk in the clear: download requests and
    // the add-on list of Halo without an account.
    const auto protector = halo::platform::createDataProtector();
    // Halo without an account: its documents live in the app's local data
    // folder, and people search uses the viewer's own TMDB key.
    halo::core::device::TmdbKeyStore tmdbKey(secrets, transport);
    halo::core::device::DeviceMode deviceMode(
        {QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) +
             QStringLiteral("/device"),
         protector.get(),
         transport,
         [&tmdbKey] { return tmdbKey.usable(); },
         [&tmdbKey](const halo::core::people::TmdbCredential& refused) {
             tmdbKey.markRefused(refused);
         },
         {}});
    tmdbKey.load();
    halo::core::SessionManager sessions(
        {serverUrl.value_or(QString()), transport, secrets, &opener, {}, &deviceMode});
    halo::app::AppSession appSession(sessions);
    halo::app::AppData appData(sessions, settings);
    // Whoever signs in next starts at Home, not on the last account's pages.
    QObject::connect(&appData, &halo::app::AppData::accountEnding, &navigator,
                     &halo::app::Navigator::reset);
    halo::app::HomeModel homeModel(appData);
    halo::app::DetailModel detailModel(appData, prefs);
    halo::app::CatalogPager catalogPager(appData);
    // Downloads: the engine keeps its index and sealed requests in the app's
    // data folder and the videos in the person's Videos folder.
    halo::core::downloads::DownloadEngine::Options downloadOptions;
    downloadOptions.dataDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    const QString defaultFolder =
        qEnvironmentVariableIsSet("HALO_DOWNLOADS")
            ? qEnvironmentVariable("HALO_DOWNLOADS")
            : halo::core::downloads::chooseDefaultFolder(
                  QStandardPaths::writableLocation(QStandardPaths::MoviesLocation),
                  QStandardPaths::writableLocation(QStandardPaths::HomeLocation),
                  halo::core::downloads::cloudRootsFromEnvironment(),
                  QStringLiteral("Halo"), QStringLiteral("Halo Downloads"));
    // The folder the person chose last, and the ones they used before it.
    downloadOptions.downloadRoot =
        qEnvironmentVariableIsSet("HALO_DOWNLOADS")
            ? defaultFolder
            : settings.value(QStringLiteral("downloads/folder"), defaultFolder).toString();
    downloadOptions.formerRoots = settings.value(QStringLiteral("downloads/former")).toStringList();
    downloadOptions.protector = protector.get();
    // The logo and the 16:9 picture saved beside each finished video.
    const halo::app::SidecarPictures sidecarPictures;
    downloadOptions.pictures = &sidecarPictures;
    halo::core::downloads::DownloadService downloadEngine(downloadOptions);
    halo::app::DownloadsModel downloadsModel(downloadEngine, appData);
    // The taskbar button's progress and the "Ready to watch" notification.
    halo::app::DownloadAttentionPresenter downloadAttention(downloadsModel, *appWindow);
    // This PC's data of Halo without an account moves into the account
    // signed in to, downloads included.
    halo::app::DeviceDataMove deviceDataMove(sessions, downloadEngine, settings);
    QObject::connect(&deviceDataMove, &halo::app::DeviceDataMove::moved, &appData,
                     &halo::app::AppData::reload);
    QObject::connect(&deviceDataMove, &halo::app::DeviceDataMove::addonsNotMoved, &appSession,
                     &halo::app::AppSession::reportAddonsNotMoved);
    // A TMDB key saved, removed or refused turns people search on or off at once.
    QObject::connect(&tmdbKey, &halo::core::device::TmdbKeyStore::changed, &appData, [&appData, &sessions] {
        if (sessions.state() == halo::core::SessionManager::State::Device) {
            appData.capabilities.refresh();
        }
    });
    halo::app::LibraryModel libraryModel(appData);
    halo::app::HistoryModel historyModel(appData);
    // Home and History hold their rebuilds while the player covers them
    // (as Main.qml's `playing` tells it): playback reports progress every
    // 20 seconds, and rebuilding them meanwhile drops video frames.
    QObject::connect(&navigator, &halo::app::Navigator::screenChanged, &historyModel,
                     [&navigator, &homeModel, &historyModel] {
                         const bool covered =
                             navigator.screen().value(QStringLiteral("name")).toString() ==
                             u"player";
                         homeModel.setHeld(covered);
                         historyModel.setHeld(covered);
                     });
    halo::app::SearchModel searchModel(appData, settings);
    halo::app::PersonModel personModel(appData);
    halo::app::SettingsModel settingsModel(appData, appSession, prefs, downloadEngine, settings,
                                           transport);
    settingsModel.setAppliedInterfaceScale(appliedInterfaceScale);
    settingsModel.setDecoderMemory(&decoderMemory);
    // Starts a new Halo, which waits for this one (`--restarted`), and closes
    // this one the usual way, so what is playing is saved first.
    QObject::connect(&settingsModel, &halo::app::SettingsModel::restartRequested, appWindow.get(),
                     [&appWindow] {
                         QStringList arguments = QCoreApplication::arguments().mid(1);
                         // Already followed: the new Halo must not play it again.
                         arguments.removeIf([](const QString& argument) {
                             return argument.startsWith(QStringLiteral("--link="));
                         });
                         if (!arguments.contains(QStringLiteral("--restarted"))) {
                             arguments.append(QStringLiteral("--restarted"));
                         }
                         if (!QProcess::startDetached(QCoreApplication::applicationFilePath(),
                                                      arguments)) {
                             qWarning() << "Could not start Halo again";
                             return;
                         }
                         appWindow->requestClose();
                     });
    halo::app::TmdbKeyModel tmdbKeyModel(tmdbKey, opener);
    // The account's profile picture, kept on this PC between launches.
    const QString accountPictureDirectory =
        QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) +
        QStringLiteral("/account-picture");
    halo::app::AccountPicture accountPicture(appSession, accountPictureDirectory);
    halo::app::PlaybackSession playback(
        appData, player,
        [&downloadEngine] {
            return halo::core::downloads::resolveRoots(downloadEngine.approvedRoots());
        },
        [&prefs] { return prefs.resumePlayback(); });
    halo::core::SubtitleMemory subtitleMemory(settings);
    halo::app::PlayerTracks tracks(appData, player, subtitleMemory, prefs);
    halo::app::PlayerChapters chapters(player);
    // Every file, so a pasted link never inherits the last video's subtitles.
    QObject::connect(&playback, &halo::app::PlaybackSession::opened, &tracks,
                     &halo::app::PlayerTracks::loadExternal);
    halo::app::SourcesModel sourcesModel(appData, prefs);
    // The title page's "Ways to watch" asks for the same list, apart from the sheet.
    halo::app::SourcesModel availabilityModel(appData, prefs);
    // What just played may have used a play: the title page counts again.
    QObject::connect(&playback, &halo::app::PlaybackSession::changed, &availabilityModel,
                     [&playback, &availabilityModel] {
                         if (!playback.active()) {
                             availabilityModel.allowance()->refresh();
                         }
                     });
    halo::app::NextEpisode nextEpisode(
        appData, playback, sourcesModel, player, [&downloadsModel](const QString& videoId) {
            return downloadsModel.savedSourceOf(videoId);
        });
    halo::app::LinkOpener linkOpener(
        appSession, appData, navigator, sourcesModel,
        {[&playback](const QVariantMap& subject, const QVariantMap& source) {
             playback.start(subject, source);
         },
         [&playback] {
             if (playback.active()) {
                 playback.stop();
             }
         }});
    halo::app::PresenceBridge presence(prefs, playback, player);
    halo::app::AppVolume appVolume(player);
    // Measures the line while streams play, for the sources sheet's ranking.
    halo::app::LineSpeedMeter lineSpeed(player, prefs);
    // The fill choice is kept between runs.
    player.setFill(prefs.fillPicture());
    QObject::connect(&player, &halo::mpv::MpvPlayer::fillChanged, &player,
                     [&player, &prefs] { prefs.setFillPicture(player.fill()); });
    halo::app::ScrubPreview scrubPreview(halo::mpv::MpvApi::shared());
    // A frame-by-frame account of playback for chasing stutter, only when
    // `HALO_PLAYBACK_STATS` names a file to write it to.
    std::unique_ptr<halo::app::PlaybackStats> playbackStats;
    if (const QString statsPath = qEnvironmentVariable("HALO_PLAYBACK_STATS");
        !statsPath.isEmpty()) {
        playbackStats = std::make_unique<halo::app::PlaybackStats>(player, statsPath);
        if (!playbackStats->isOpen()) {
            qWarning().noquote() << "Cannot write the playback stats to" << statsPath;
            playbackStats.reset();
        } else {
            QObject::connect(&scrubPreview, &halo::app::ScrubPreview::frameChanged,
                             playbackStats.get(),
                             [stats = playbackStats.get()] { stats->notePreviewFrame(); });
        }
    }
    halo::app::HeroLogoJudge heroLogo;
    // Home's carousel judges its own logos: the title page's answer must not
    // follow the carousel as it turns.
    halo::app::HeroLogoJudge homeHeroLogo;
    // Every video it opens, a pasted link too: `started` comes only for one
    // with an identity.
    QObject::connect(
        &playback, &halo::app::PlaybackSession::opened, &scrubPreview,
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
    // The installed app's updates and the retired app it replaces: the
    // person's own runs only, never a check run. HALO_UPDATE_FEED in the
    // environment names another feed (a folder of release files, for a test).
    const QString updateFeed = qEnvironmentVariableIsSet("HALO_UPDATE_FEED")
                                   ? qEnvironmentVariable("HALO_UPDATE_FEED")
                                   : QStringLiteral(HALO_UPDATE_FEED);
    halo::app::UpdateController updates(
        scripted ? nullptr : halo::platform::makeUpdater(updateFeed), {});
    // The installed Halo answers `halo:` links; a build folder's copy, which
    // is never updated either, leaves them to it.
    if (updates.state() != halo::app::UpdateController::State::Unavailable) {
        halo::platform::registerLinkScheme(QCoreApplication::applicationFilePath());
    }
    // Started from an AppImage (Linux), the app puts itself in the desktop's
    // menu, as an installer would: a few small files, written only when they
    // changed (the AppImage moved, or brought new icons).
    if (const auto appImage = halo::platform::runningAppImage(); appImage && !scripted) {
        static_cast<void>(halo::platform::writeAppImageEntry(*appImage));
    }
    halo::app::OldAppNotice::Platform oldAppPlatform;
    if (!scripted) {
        oldAppPlatform.find = &halo::platform::findOldInstall;
        oldAppPlatform.uninstall = &halo::platform::startUninstaller;
        oldAppPlatform.clean = []() {
            const auto result = halo::platform::removeOldAppData(halo::platform::oldAppLocations());
            return result.filesLeft == 0;
        };
    } else {
        oldAppPlatform.find = []() -> std::optional<halo::platform::OldInstall> {
            return std::nullopt;
        };
        oldAppPlatform.uninstall =
            [](const halo::platform::OldInstall&) -> halo::core::Result<void> {
            return std::unexpected(halo::core::Error{halo::core::ErrorKind::Unsupported,
                                                     QStringLiteral("not in a check run")});
        };
    }
    halo::app::OldAppNotice oldApp(settings, std::move(oldAppPlatform), {});

    // Posters and backdrops are kept on disk, so the next visit (and the next
    // launch) draws them without asking the network again.
    const QString imageCacheDirectory =
        QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/images");
    halo::app::CachedNetworkFactory imageCache(imageCacheDirectory);
    // Pictures are read from this PC only in the app's own folders; any other
    // `file:` address (an add-on can send one) is refused before it opens.
    const halo::app::LocalPictures localPictures([&downloadEngine, accountPictureDirectory] {
        return halo::core::downloads::resolveRoots(downloadEngine.approvedRoots()
                                                   << accountPictureDirectory);
    });
    halo::app::LocalFileInterceptor localFiles(localPictures);
    QQmlApplicationEngine engine;
    engine.addUrlInterceptor(&localFiles);
    engine.setNetworkAccessManagerFactory(&imageCache);
    // The engine owns its image providers.
    engine.addImageProvider(
        QString::fromLatin1(halo::app::IconImageProvider::kProviderId),
        new halo::app::IconImageProvider);  // NOLINT(cppcoreguidelines-owning-memory)
    // Cards' artwork, cut and averaged to the frame's own pixels.
    engine.addImageProvider(QString::fromLatin1(halo::app::ArtworkImageProvider::kProviderId),
                            new halo::app::ArtworkImageProvider(
                                imageCacheDirectory,
                                localPictures));  // NOLINT(cppcoreguidelines-owning-memory)
    engine.addImageProvider(QString::fromLatin1(halo::app::ScrubImageProvider::kProviderId),
                            new halo::app::ScrubImageProvider(
                                scrubPreview.store()));  // NOLINT(cppcoreguidelines-owning-memory)
    engine.setInitialProperties({
        {QStringLiteral("player"), QVariant::fromValue(&player)},
        {QStringLiteral("windowFrame"), QVariant::fromValue(appWindow.get())},
        {QStringLiteral("theme"), QVariant::fromValue(&theme)},
        {QStringLiteral("navigator"), QVariant::fromValue(&navigator)},
        {QStringLiteral("session"), QVariant::fromValue(&appSession)},
        {QStringLiteral("signIn"), QVariant::fromValue(&signIn)},
        {QStringLiteral("home"), QVariant::fromValue(&homeModel)},
        {QStringLiteral("detail"), QVariant::fromValue(&detailModel)},
        {QStringLiteral("catalogPager"), QVariant::fromValue(&catalogPager)},
        {QStringLiteral("playback"), QVariant::fromValue(&playback)},
        {QStringLiteral("downloads"), QVariant::fromValue(&downloadsModel)},
        {QStringLiteral("downloadAttention"), QVariant::fromValue(&downloadAttention)},
        {QStringLiteral("library"), QVariant::fromValue(&libraryModel)},
        {QStringLiteral("history"), QVariant::fromValue(&historyModel)},
        {QStringLiteral("search"), QVariant::fromValue(&searchModel)},
        {QStringLiteral("person"), QVariant::fromValue(&personModel)},
        {QStringLiteral("appVolume"), QVariant::fromValue(&appVolume)},
        {QStringLiteral("scrubPreview"), QVariant::fromValue(&scrubPreview)},
        {QStringLiteral("heroLogo"), QVariant::fromValue(&heroLogo)},
        {QStringLiteral("homeHeroLogo"), QVariant::fromValue(&homeHeroLogo)},
        {QStringLiteral("nextEpisode"), QVariant::fromValue(&nextEpisode)},
        {QStringLiteral("settingsModel"), QVariant::fromValue(&settingsModel)},
        {QStringLiteral("tmdbKeyModel"), QVariant::fromValue(&tmdbKeyModel)},
        {QStringLiteral("accountPicture"), QVariant::fromValue(&accountPicture)},
        {QStringLiteral("updates"), QVariant::fromValue(&updates)},
        {QStringLiteral("oldApp"), QVariant::fromValue(&oldApp)},
        {QStringLiteral("tracks"), QVariant::fromValue(&tracks)},
        {QStringLiteral("chapters"), QVariant::fromValue(&chapters)},
        {QStringLiteral("sources"), QVariant::fromValue(&sourcesModel)},
        {QStringLiteral("availability"), QVariant::fromValue(&availabilityModel)},
        {QStringLiteral("playerMode"), parser.isSet(playerMode)},
        {QStringLiteral("gallery"), parser.isSet(gallery)},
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

    appWindow->attach(*interfaceWindow);
    // Check runs never show a notification: they are nobody's downloads.
    downloadAttention.attach(halo::platform::makeAttentionSurface(
        *interfaceWindow,
        {QStringLiteral("LastProjects.Halo"), QStringLiteral("Halo"),
         QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) +
             QStringLiteral("/notification-icon.png"),
         !scripted}));
    halo::app::TextFocusRelease::install(*interfaceWindow);
    halo::diagnostics::reportDisplay(*interfaceWindow);
    // A size the person chose is kept for the next start: a plain window
    // (neither maximized, fullscreen nor minimized) that is no longer the size
    // it opened at. One they never resized saves nothing, so the default
    // stays the default.
    if (!scripted) {
        // Attaching lays the client area over the caption, which made it
        // that much taller than chosen; set the whole of it to the size, so
        // the size kept below opens as the same size next time.
        interfaceWindow->resize(startSize);
        QObject::connect(&app, &QCoreApplication::aboutToQuit, interfaceWindow,
                         [interfaceWindow, startSize, &prefs] {
                             if (interfaceWindow->windowStates() != Qt::WindowNoState) {
                                 return;
                             }
                             const QSize size = interfaceWindow->size();
                             if (size != startSize) {
                                 prefs.setWindowSize(size);
                             }
                         });
    }
    if (parser.isSet(systemMenuCheck)) {
        QTimer::singleShot(parser.value(systemMenuCheck).toInt(), appWindow.get(),
                           [&appWindow] { appWindow->showSystemMenu(); });
    }
    if (activation.has_value()) {
        // A second launch asks this one to come forward.
        QObject::connect(&*activation, &halo::platform::ActivationServer::activationRequested,
                         interfaceWindow, [&appWindow, &linkOpener](const QString& link) {
                             appWindow->bringForward();
                             if (!link.isEmpty()) {
                                 linkOpener.open(link);
                             }
                         });
    }
    // Keep the event loop and render thread running while mpv unloads. The
    // first close owns the exit code, including a failed scripted check.
    QTimer quitTimeout;
    quitTimeout.setSingleShot(true);
    const auto requestExit = [&quitTimeout, &player, &playback](int code) {
        if (quitTimeout.isActive()) {
            return;
        }
        // mpv's position stops coming in once it starts shutting down.
        playback.prepareToClose();
        QObject::connect(&quitTimeout, &QTimer::timeout, &quitTimeout, [code] {
            qWarning() << "Timed out waiting for mpv shutdown";
            QCoreApplication::exit(code);
        });
        QObject::connect(&player, &halo::mpv::MpvPlayer::shutdownFinished, &quitTimeout,
                         [code] { QCoreApplication::exit(code); });
        quitTimeout.start(kPlayerQuitTimeout);
        player.shutdown();
    };
    // Every way of closing ends here. `exit`, not `quit`: Qt 6's `quit` first
    // asks each window to close, and the window turns that request back into
    // `closeRequested` (so all closes take this one path), which made `quit`
    // give up and be asked again, forever: the app spun with its window up.
    QObject::connect(
        appWindow.get(), &halo::platform::AppWindow::closeRequested, &quitTimeout,
        [requestExit] { requestExit(0); }, Qt::QueuedConnection);
    // The updater waits for the app to end: it closes the usual way.
    QObject::connect(&updates, &halo::app::UpdateController::quitRequested, appWindow.get(),
                     &halo::platform::AppWindow::requestClose);
    updates.start();

    // Both windows stay hidden until the first page is in place: the title
    // bar and its buttons are part of the page, so an earlier window would be
    // an empty rectangle with nothing to move or close it by. A page that
    // never reports in still gets a window after the fallback, so the app
    // can never start invisible.
    // Check runs open past the edge of the desktop without taking focus, so
    // they never cover what the person is doing. The self-test is the
    // exception: it moves and resizes the window on the desktop. So is
    // HALO_CHECK_ON_SCREEN=1, for a check of what a display shows (an HDR
    // display gives an HDR swapchain only to a window that opens on it).
    const bool offScreen = scripted && !parser.isSet(selfTest) &&
                           qEnvironmentVariableIntValue("HALO_CHECK_ON_SCREEN") == 0;
    bool revealed = false;
    const auto reveal = [&revealed, &appWindow, offScreen] {
        if (std::exchange(revealed, true)) {
            return;
        }
        if (offScreen) {
            appWindow->showOffScreen();
        } else {
            appWindow->show();
        }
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
    if (parser.isSet(followLink)) {
        linkOpener.open(parser.value(followLink));
    }
    if (needsServer) {
        appSession.restore();
        signIn.discover();
    }
    if (parser.isSet(playerMode)) {
        // Once the window has drawn a frame: mpv's render API needs the scene
        // to ask for frames, and frames it decodes before then are dropped.
        const QString target =
            positional.isEmpty() ? QString::fromLatin1(kDefaultMedia) : positional.constFirst();
        QObject::connect(
            interfaceWindow, &QQuickWindow::frameSwapped, &player,
            [&player, &scrubPreview, target] {
                player.loadFile(target);
                // The seek bar's pictures come from the same file.
                scrubPreview.open(target, {});
            },
            static_cast<Qt::ConnectionType>(Qt::QueuedConnection | Qt::SingleShotConnection));
    }

    // Declared last, so it is gone before the windows and the player it drives.
    std::optional<halo::diagnostics::SelfTest> selfTestRun;
    if (parser.isSet(selfTest)) {
        halo::diagnostics::SelfTest::Options options;
        options.outputDir = parser.value(selfTest);
        options.subtitleFile = parser.value(subtitle);
        options.pacingSeconds = parser.value(pacing).toInt();
        options.gallery = parser.isSet(gallery);
        selfTestRun.emplace(*interfaceWindow, *appWindow, player, theme, std::move(options));
        QObject::connect(&*selfTestRun, &halo::diagnostics::SelfTest::finished, &quitTimeout,
                         requestExit);
    }

    std::optional<halo::diagnostics::AuthSmoke> authSmoke;
    if (parser.isSet(smoke)) {
        authSmoke.emplace(parser.value(smoke), appSession, signIn,
                          halo::diagnostics::AuthSmoke::Pages{
                              &homeModel, &detailModel, &sourcesModel, &catalogPager, &playback,
                              &appData, &downloadsModel, &libraryModel, &historyModel, &searchModel,
                              &settingsModel, &tracks, &appVolume, &scrubPreview, &player,
                              &navigator, interfaceWindow});
        QObject::connect(&*authSmoke, &halo::diagnostics::AuthSmoke::finished, &quitTimeout,
                         requestExit);
    }
    if (parser.isSet(snapshot)) {
        QTimer::singleShot(parser.value(snapshotAfter).toInt(), &quitTimeout,
                           [interfaceWindow, path = parser.value(snapshot), requestExit] {
                               const bool saved =
                                   halo::diagnostics::windowPicture(*interfaceWindow).save(path);
                               requestExit(saved ? 0 : 1);
                           });
    }

    const int exitCode = QGuiApplication::exec();
    // What Discord shows is taken down before the program goes.
    presence.shutdown();
    return exitCode;
}
