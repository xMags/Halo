#include "diagnostics/SelfTest.h"
#include "layout/VideoMargin.h"
#include "mpv/MpvPlayer.h"
#include "window/WindowPair.h"

#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>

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
    const double ratio = halo::player::topMarginRatio(
        reserve, pair.videoAreaPixelSize().height(), devicePixelRatio);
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
    parser.addOptions({selfTest, pacing, subtitle});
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

    QQmlApplicationEngine engine;
    engine.setInitialProperties({
        {QStringLiteral("player"), QVariant::fromValue(&player)},
        {QStringLiteral("windowFrame"), QVariant::fromValue(pair.get())},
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

    pair->show();
    updateMargin();

    const QStringList positional = parser.positionalArguments();
    player.loadFile(positional.isEmpty() ? QString::fromLatin1(kDefaultMedia)
                                         : positional.constFirst());

    // Declared last, so it is gone before the windows and the player it drives.
    std::optional<halo::diagnostics::SelfTest> selfTestRun;
    if (parser.isSet(selfTest)) {
        halo::diagnostics::SelfTest::Options options;
        options.outputDir = parser.value(selfTest);
        options.subtitleFile = parser.value(subtitle);
        options.pacingSeconds = parser.value(pacing).toInt();
        selfTestRun.emplace(*interfaceWindow, *pair, player, std::move(options));
    }

    return QGuiApplication::exec();
}
