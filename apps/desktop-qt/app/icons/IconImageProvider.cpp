#include "icons/IconImageProvider.h"

#include <QColor>
#include <QFile>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpression>
#include <QSvgRenderer>
#include <QUrlQuery>

namespace halo::app {

namespace {

constexpr QSize kDefaultSize{16, 16};
/// Above this a request is a mistake, not an icon.
constexpr int kMaximumSide = 1024;

/// The colour in a request, or opaque black when it is missing or malformed.
QColor colourParameter(const QUrlQuery& query, const QString& name) {
    const QColor colour = QColor::fromString(query.queryItemValue(name, QUrl::FullyDecoded));
    return colour.isValid() ? colour : QColor(Qt::black);
}

QImage transparentImage(const QSize& size) {
    QImage image(size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    return image;
}

/// A single-colour SVG icon, in `colour`.
QImage renderIcon(const QString& path, const QColor& colour, const QSize& size) {
    // Only names made of plain characters reach the file system.
    static const QRegularExpression validPath(QStringLiteral("^[a-z]+/[A-Za-z0-9]+\\z"));
    QFile file(QStringLiteral(":/qt/qml/Halo/Ui/icons/%1.svg").arg(path));
    if (!validPath.match(path).hasMatch() || !file.open(QIODevice::ReadOnly)) {
        return transparentImage(size);
    }

    // The files name their one ink as `#212121` (the Fluent set) or
    // `currentColor` (the player set). The alpha is applied when painting,
    // because the SVG renderer reads colours without it.
    QByteArray svg = file.readAll();
    const QByteArray ink = colour.name(QColor::HexRgb).toLatin1();
    svg.replace("#212121", ink);
    svg.replace("currentColor", ink);

    QSvgRenderer renderer(svg);
    QImage image = transparentImage(size);
    if (!renderer.isValid()) {
        return image;
    }
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setOpacity(colour.alphaF());
    renderer.setAspectRatioMode(Qt::KeepAspectRatio);
    renderer.render(&painter, QRectF(QPointF(0, 0), QSizeF(size)));
    return image;
}

/// The Halo mark: an H whose crossbar is a tilted ring, passing behind the H
/// at the top and in front of it at the bottom. Drawn on a 64-unit square.
/// The bars stand clear of the front half of the ring; that gap is cut out
/// of the bars, not painted, so the mark sits on any surface.
QImage renderMark(const QColor& accent, const QColor& ink, const QSize& size) {
    // At or below this the ring would thin past a pixel, so it is heavier.
    constexpr int kSmallMark = 24;
    const bool small = size.width() <= kSmallMark;
    const qreal ringWidth = small ? 7.0 : 5.0;
    const qreal clearance = small ? 3.0 : 5.0;

    const QRectF ringBounds(5.0, 24.5, 54.0, 19.0);
    QPainterPath backHalf;
    backHalf.arcMoveTo(ringBounds, 180.0);
    backHalf.arcTo(ringBounds, 180.0, -180.0);
    QPainterPath frontHalf;
    frontHalf.arcMoveTo(ringBounds, 180.0);
    frontHalf.arcTo(ringBounds, 180.0, 180.0);

    const auto prepare = [&size](QPainter& painter) {
        painter.setRenderHint(QPainter::Antialiasing);
        painter.scale(size.width() / 64.0, size.height() / 64.0);
    };
    const auto tiltRing = [](QPainter& painter) {
        painter.translate(32.0, 34.0);
        painter.rotate(-16.0);
        painter.translate(-32.0, -34.0);
    };
    const auto ringPen = [](const QColor& colour, qreal width) {
        return QPen(colour, width, Qt::SolidLine, Qt::RoundCap);
    };

    // The bars, with the front ring's path erased from them.
    QImage bars = transparentImage(size);
    {
        QPainter painter(&bars);
        prepare(painter);
        painter.setPen(Qt::NoPen);
        painter.setBrush(accent);
        painter.drawRoundedRect(QRectF(13.0, 7.0, 12.0, 50.0), 6.0, 6.0);
        painter.drawRoundedRect(QRectF(39.0, 7.0, 12.0, 50.0), 6.0, 6.0);
        painter.setCompositionMode(QPainter::CompositionMode_DestinationOut);
        tiltRing(painter);
        painter.strokePath(frontHalf, ringPen(Qt::black, ringWidth + clearance));
    }

    QImage image = transparentImage(size);
    QPainter painter(&image);
    painter.save();
    prepare(painter);
    tiltRing(painter);
    painter.strokePath(backHalf, ringPen(ink, ringWidth));
    painter.restore();
    painter.drawImage(0, 0, bars);
    prepare(painter);
    tiltRing(painter);
    painter.strokePath(frontHalf, ringPen(ink, ringWidth));
    return image;
}

}  // namespace

IconImageProvider::IconImageProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}

QImage IconImageProvider::requestImage(const QString& id, QSize* size, const QSize& requestedSize) {
    QSize target =
        requestedSize.isValid() && !requestedSize.isEmpty() ? requestedSize : kDefaultSize;
    target = target.boundedTo(QSize(kMaximumSide, kMaximumSide));
    if (size != nullptr) {
        *size = target;
    }

    const qsizetype queryStart = id.indexOf(u'?');
    const QString path = queryStart < 0 ? id : id.left(queryStart);
    const QUrlQuery query(queryStart < 0 ? QString() : id.mid(queryStart + 1));

    if (path == QLatin1StringView("mark")) {
        return renderMark(colourParameter(query, QStringLiteral("accent")),
                          colourParameter(query, QStringLiteral("ink")), target);
    }
    return renderIcon(path, colourParameter(query, QStringLiteral("color")), target);
}

}  // namespace halo::app
