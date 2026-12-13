#pragma once

#include "downloads/DownloadAttention.h"

#include <QObject>
#include <QString>

#include <memory>

class QWindow;

namespace halo::platform {

/// Who the app is to the system's notifications.
struct AttentionIdentity {
    /// The id the notifications are filed under (an AppUserModelID on
    /// Windows), registered for this user when notifications are on.
    QString appId;
    QString displayName;
    /// An image file shown beside the app's notifications; may be empty.
    QString iconPath;
    /// Off for check runs: they never show anything outside their window.
    bool notifications = false;
};

/// Where the app shows its downloads outside its window: the progress on its
/// taskbar button, and a notification when one finishes. Both are a courtesy:
/// where the system refuses them, nothing else changes.
///
/// GUI thread only; the window must outlive it.
class AttentionSurface : public QObject {
    Q_OBJECT

public:
    using QObject::QObject;

    /// Shows this progress on the window's taskbar button.
    virtual void showProgress(const core::downloads::TaskbarProgress& progress) = 0;
    /// Shows a notification, given as the toast XML Windows reads (see
    /// `readyToWatchToastXml`). Nothing when notifications are off.
    virtual void notify(const QString& toastXml) = 0;

signals:
    /// A notification of this run was clicked, with the arguments its click
    /// carried. Delivered on the GUI thread.
    void notificationActivated(const QString& arguments);
};

/// The surface for this platform, for the app's window.
[[nodiscard]] std::unique_ptr<AttentionSurface> makeAttentionSurface(QWindow& window,
                                                                     AttentionIdentity identity);

}  // namespace halo::platform
