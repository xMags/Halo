#pragma once

#include "mpv/MpvPlayer.h"

#include <QPointer>
#include <QtQml/qqmlregistration.h>
#include <QtQuick/QQuickFramebufferObject>

namespace halo::mpv {

/// A QML item that shows mpv's video. QML draws its overlay as ordinary items
/// on top, in the same scene, so there is no second window to composite.
///
/// Rendering goes through libmpv's OpenGL render API into the item's
/// framebuffer, so the scene graph must run on OpenGL (set in `main`).
class MpvVideoItem : public QQuickFramebufferObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(MpvVideo)
    Q_PROPERTY(halo::mpv::MpvPlayer* player READ player CONSTANT)

public:
    explicit MpvVideoItem(QQuickItem* parent = nullptr);

    [[nodiscard]] MpvPlayer* player() const noexcept { return player_; }

    [[nodiscard]] Renderer* createRenderer() const override;

private:
    MpvPlayer* player_;  // child QObject, destroyed with the item
};

}  // namespace halo::mpv
