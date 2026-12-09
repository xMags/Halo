#include "diagnostics/DisplayReport.h"

#include <QLoggingCategory>
#include <QQuickWindow>
#include <QScreen>
#include <QString>
#include <QtVersion>

namespace halo::diagnostics {

namespace {

Q_LOGGING_CATEGORY(lcDisplay, "halo.display")

QString textRenderTypeName(QQuickWindow::TextRenderType type) {
    switch (type) {
    case QQuickWindow::QtTextRendering:
        return QStringLiteral("QtTextRendering");
    case QQuickWindow::NativeTextRendering:
        return QStringLiteral("NativeTextRendering");
    case QQuickWindow::CurveTextRendering:
        return QStringLiteral("CurveTextRendering");
    }
    return QStringLiteral("unknown (%1)").arg(static_cast<int>(type));
}

void logState(const QQuickWindow& window) {
    const QScreen* const screen = window.screen();
    qCInfo(lcDisplay).noquote()
        << QStringLiteral("Qt %1 (built with %2), text: %3, screen %4 DPR %5, window DPR %6 "
                          "(effective %7)")
               .arg(QString::fromLatin1(qVersion()), QStringLiteral(QT_VERSION_STR),
                    textRenderTypeName(QQuickWindow::textRenderType()),
                    screen != nullptr ? screen->name() : QStringLiteral("(none)"))
               .arg(screen != nullptr ? screen->devicePixelRatio() : 0.0)
               .arg(window.devicePixelRatio())
               .arg(window.effectiveDevicePixelRatio());
}

}  // namespace

void reportDisplay(QQuickWindow& window) {
    logState(window);
    QObject::connect(&window, &QWindow::screenChanged, &window,
                     [&window](QScreen*) { logState(window); });
}

}  // namespace halo::diagnostics
