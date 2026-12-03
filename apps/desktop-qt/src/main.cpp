#include "diagnostics/SelfTest.h"
#include "mpv/MpvVideoItem.h"

#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QSurfaceFormat>

namespace {

// With no media given, play mpv's own generated test pattern so the prototype
// is self-contained and needs no file on disk.
constexpr auto kDefaultMedia = "av://lavfi:testsrc2=size=1280x720:rate=30";

}  // namespace

int main(int argc, char* argv[]) {
    // libmpv's render API draws through OpenGL, so the scene graph must too.
    QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);

    QSurfaceFormat format;
    format.setVersion(3, 3);
    format.setProfile(QSurfaceFormat::CoreProfile);
    format.setSwapInterval(1);
    QSurfaceFormat::setDefaultFormat(format);

    const QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(QStringLiteral("halo-qt"));

    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addPositionalArgument(QStringLiteral("media"), QStringLiteral("File or URL to play."));
    const QCommandLineOption selfTest(QStringLiteral("selftest"),
                                      QStringLiteral("Capture a frame to <png>, print the result and exit."),
                                      QStringLiteral("png"));
    parser.addOption(selfTest);
    parser.process(app);

    QQmlApplicationEngine engine;
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app,
        [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("Halo.Prototype", "Main");
    if (engine.rootObjects().isEmpty()) {
        return 1;
    }

    auto* const window = qobject_cast<QQuickWindow*>(engine.rootObjects().constFirst());
    auto* const video = window != nullptr ? window->findChild<halo::mpv::MpvVideoItem*>() : nullptr;
    if (video == nullptr) {
        qCritical("Main.qml has no MpvVideo item");
        return 1;
    }

    halo::mpv::MpvPlayer& player = *video->player();
    if (!player.available()) {
        qCritical().noquote() << player.errorText();
        return 1;
    }

    const QStringList positional = parser.positionalArguments();
    player.loadFile(positional.isEmpty() ? QString::fromLatin1(kDefaultMedia) : positional.constFirst());

    // Parented to the window so it ends with the scene.
    if (parser.isSet(selfTest)) {
        new halo::diagnostics::SelfTest(*window, player, parser.value(selfTest), window);
    }

    return QGuiApplication::exec();
}
