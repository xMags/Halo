#include "diagnostics/SelfTest.h"
#include "icons/IconImageProvider.h"
#include "layout/VideoMargin.h"
#include "mpv/MpvPlayer.h"
#include "navigation/Navigator.h"
#include "theme/Fonts.h"
#include "theme/ThemeContext.h"
#include "window/WindowPair.h"

#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QStyleHints>
#include <QTimer>

#include <chrono>
#include <memory>
#include <optional>
#include <utility>

namespace {

// With no media given, play mpv's own generated test pattern so the app is
// self-contained and needs no file on disk.
constexpr auto kDefaultMedia = "av://lavfi:testsrc2=size=1280x720:rate=30";
constexpr QSize kInitialSize{1280, 720};

/// Keeps the picture clear of the app-drawn title bar while windowed.
void applyVideoMargin(halo::mpv::MpvPlayer& player, const halo::platform::WindowPair& pair,
                      double devicePixelRatio) {
    const bool reserve = pair.drawsTitleBar() && !pair.fullscreen();
    const double ratio =
        halo::player::topMarginRatio(reserve, pair.videoAreaPixelSize().height(), devicePixelRatio);
    static_cast<void>(
        player.setPropertyString("video-margin-ratio-top", QByteArray::number(ratio, 'f', 6)));
}

}  // namespace

int main(int argc, char* argv[]) {
#if defined(Q_OS_LINUX)
    // The interface window has to sit exactly over the video window, and mpv
    // has to embed into a window id. Wayland allows neither; X11 does.
    if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM")) {
        qputenv("QT_QPA_PLATFORM", "xcb");
    }
#endif
    // The interface window is see-through wherever the video should show.
    QQuickWindow::setDefaultAlphaBuffer(true);

    const QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(QStringLiteral("HaloPreview"));
    QGuiApplication::setApplicationDisplayName(QStringLiteral("Halo Preview"));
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
        QStringLiteral("theme"), QStringLiteral("Start in this theme: light, dark or system."),
        QStringLiteral("name"), QStringLiteral("system"));
    parser.addOptions({selfTest, pacing, subtitle, gallery, themeChoice});
    parser.process(app);

    // Order matters for teardown: the engine (interface window) goes first,
    // then mpv, and the host window mpv painted into goes last.
    const std::unique_ptr<halo::platform::WindowPair> pair =
        halo::platform::createWindowPair(QGuiApplication::applicationDisplayName(), kInitialSize);
    halo::mpv::MpvPlayer player(pair->hostWindowId());
    if (!player.available()) {
        qCritical().noquote() << player.errorText();
        return 1;
    }

    halo::app::ThemeContext theme(*QGuiApplication::styleHints(), halo::app::loadFontFamilies());
    if (parser.value(themeChoice) == QLatin1StringView("light")) {
        theme.setChoice(halo::app::ThemeContext::Choice::Light);
    } else if (parser.value(themeChoice) == QLatin1StringView("dark")) {
        theme.setChoice(halo::app::ThemeContext::Choice::Dark);
    }

    halo::app::Navigator navigator;

    QQmlApplicationEngine engine;
    // The engine owns its image providers.
    engine.addImageProvider(
        QString::fromLatin1(halo::app::IconImageProvider::kProviderId),
        new halo::app::IconImageProvider);  // NOLINT(cppcoreguidelines-owning-memory)
    engine.setInitialProperties({
        {QStringLiteral("player"), QVariant::fromValue(&player)},
        {QStringLiteral("windowFrame"), QVariant::fromValue(pair.get())},
        {QStringLiteral("theme"), QVariant::fromValue(&theme)},
        {QStringLiteral("navigator"), QVariant::fromValue(&navigator)},
        {QStringLiteral("gallery"), parser.isSet(gallery)},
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
    const auto updateMargin = [&player, &pair, interfaceWindow] {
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
    bool revealed = false;
    const auto reveal = [&revealed, &pair, updateMargin] {
        if (std::exchange(revealed, true)) {
            return;
        }
        pair->show();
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
    if (!parser.isSet(gallery)) {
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

    return QGuiApplication::exec();
}
