#pragma once

#include <mutex>

class QQuickItem;

namespace halo::video {

/// Carries mpv's "a new frame is ready" callback to the video item.
///
/// mpv calls `request` from any of its threads, for as long as its render
/// context lives, which can be longer than the item: the render thread frees
/// the context only when it next deletes the item's node. The item therefore
/// never hands its own address to mpv; it hands this relay, kept alive by a
/// shared pointer the node holds, and calls `detach` from its destructor.
/// After `detach` returns no further update is posted to the item, and Qt
/// drops one already queued to a destroyed object.
///
/// Thread-safe.
class RepaintRelay {
public:
    explicit RepaintRelay(QQuickItem* item) : item_(item) {}

    /// Asks the item to repaint on its own thread. Safe from any thread.
    void request();

    /// Stops all further requests. GUI thread, from the item's destructor.
    void detach();

private:
    std::mutex mutex_;
    QQuickItem* item_;
};

}  // namespace halo::video
