#pragma once

#include "rules/PlayerRules.h"

#include <QObject>
#include <QString>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

namespace halo::app {

/// The player's rules of `core/rules/PlayerRules.h`, for QML.
class PlayerPolicy : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    using QObject::QObject;

    /// `{plate, tag, finish}` for `QualityMedal`, or empty while there is no picture.
    Q_INVOKABLE [[nodiscard]] static QVariantMap videoQuality(int width, int height,
                                                              const QString& gamma,
                                                              bool dolbyVision) {
        const auto medal =
            core::classifyVideoQuality(core::DecodedPicture{width, height, gamma, dolbyVision});
        if (!medal.has_value()) {
            return {};
        }
        return {{QStringLiteral("plate"), medal->plate},
                {QStringLiteral("tag"), medal->tag},
                {QStringLiteral("finish"), medal->finish}};
    }

    /// `{trackStyling, looks, bitmap, note}` for the subtitle track of `codec`:
    /// which appearance controls apply, whether it is a picture track, and the
    /// line under Track styling.
    Q_INVOKABLE [[nodiscard]] static QVariantMap subtitleControls(const QString& codec,
                                                                  bool keepTrackStyling) {
        const core::SubtitleFormat format = core::subtitleFormat(codec);
        const core::SubtitleControls controls = core::subtitleControls(format, keepTrackStyling);
        return {{QStringLiteral("trackStyling"), controls.trackStyling},
                {QStringLiteral("looks"), controls.looks},
                {QStringLiteral("bitmap"), format == core::SubtitleFormat::Bitmap},
                {QStringLiteral("note"), core::trackStylingNote(format, keepTrackStyling)}};
    }
};

}  // namespace halo::app
