#pragma once

class QQuickWindow;

namespace halo::diagnostics {

/// Logs how the window draws text and at what scale, once now and again
/// whenever the window moves to another screen: the Qt version, the text
/// render type, the screen's device pixel ratio (QML's
/// `Screen.devicePixelRatio`) and the window's own. Lines go to the
/// `halo.display` category, so `HALO_LOG` captures them. GUI thread only;
/// the connection lives as long as the window.
void reportDisplay(QQuickWindow& window);

}  // namespace halo::diagnostics
