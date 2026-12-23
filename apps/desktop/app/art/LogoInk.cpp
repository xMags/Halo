#include "art/LogoInk.h"

#include "browse/HeroLogoPolicy.h"

#include <QByteArray>
#include <QByteArrayView>
#include <QPainter>

#include <algorithm>
#include <cmath>

namespace halo::app {

LogoMeasure measureLogo(const QImage& logo) {
    if (logo.isNull()) {
        return {};
    }
    const int width = core::kHeroLogoSampleWidth;
    const int height = std::max(
        1, static_cast<int>(std::lround(static_cast<double>(logo.height()) * width /
                                        logo.width())));
    const QImage sample = logo.scaled(width, height, Qt::IgnoreAspectRatio,
                                      Qt::SmoothTransformation)
                              .convertToFormat(QImage::Format_RGBA8888);
    QByteArray rgba;
    rgba.reserve(static_cast<qsizetype>(width) * height * 4);
    for (int y = 0; y < sample.height(); ++y) {
        rgba.append(
            QByteArrayView(sample.constScanLine(y), static_cast<qsizetype>(width) * 4));
    }
    return {core::heroLogoLuminance(rgba), core::heroLogoCoverage(rgba)};
}

QImage readableOnDark(const QImage& logo, const QColor& ink) {
    const LogoMeasure measure = measureLogo(logo);
    const core::HeroLogoTreatment treatment =
        core::chooseHeroLogoTreatment(measure.luminance, measure.coverage, false);
    if (treatment != core::HeroLogoTreatment::Inked) {
        return logo;
    }
    QImage inked = logo.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QPainter painter(&inked);
    painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
    painter.fillRect(inked.rect(), ink);
    return inked;
}

}  // namespace halo::app
