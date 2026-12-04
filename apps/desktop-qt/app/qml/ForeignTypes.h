#pragma once

#include "mpv/MpvPlayer.h"
#include "render/VideoSurface.h"
#include "window/WindowPair.h"

#include <QtQml/qqmlregistration.h>

// Names for QML of types that live in libraries below the app. Those
// libraries do not depend on QML; the app describes their types here. Both
// are made in C++ and handed to pages as properties, never created by QML.

namespace halo::app {

struct MpvPlayerForeign {
    Q_GADGET
    QML_FOREIGN(halo::mpv::MpvPlayer)
    QML_NAMED_ELEMENT(MpvPlayer)
    QML_UNCREATABLE("Created by the application")
};

// Made in QML: the video picture, wherever a page puts it.
struct VideoSurfaceForeign {
    Q_GADGET
    QML_FOREIGN(halo::video::VideoSurface)
    QML_NAMED_ELEMENT(VideoSurface)
};

struct WindowPairForeign {
    Q_GADGET
    QML_FOREIGN(halo::platform::WindowPair)
    QML_NAMED_ELEMENT(WindowPair)
    QML_UNCREATABLE("Created by the application")
};

}  // namespace halo::app
