#pragma once

#include "attention/AttentionSurface.h"
#include "window/AppWindow.h"

#include <QObject>
#include <QSet>
#include <QString>
#include <QtQml/qqmlregistration.h>

#include <memory>

namespace halo::app {

class DownloadsModel;

/// Shows the signed-in account's downloads outside the window: the taskbar
/// button's progress, and a "Ready to watch" notification with Play when one
/// finishes while Halo is not the app in front (in front, the Downloads page
/// and the side menu already say so). A click on the notification brings the
/// window forward and asks QML to play the video or open Downloads.
/// GUI thread only.
class DownloadAttentionPresenter : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(DownloadAttention)
    QML_UNCREATABLE("Created by the application")

public:
    /// Both outlive this object.
    DownloadAttentionPresenter(DownloadsModel& downloads, platform::AppWindow& window,
                               QObject* parent = nullptr);
    ~DownloadAttentionPresenter() override;

    DownloadAttentionPresenter(const DownloadAttentionPresenter&) = delete;
    DownloadAttentionPresenter& operator=(const DownloadAttentionPresenter&) = delete;

    /// Starts showing, once the window exists. Until then nothing is shown;
    /// what finishes in between is not announced.
    void attach(std::unique_ptr<platform::AttentionSurface> surface);

signals:
    /// A notification's Play button: play this download.
    void playRequested(const QString& jobId);
    /// A click on a notification itself: show Downloads.
    void downloadsRequested();

private:
    void refresh();
    void answer(const QString& arguments);

    DownloadsModel& downloads_;
    platform::AppWindow& window_;
    std::unique_ptr<platform::AttentionSurface> surface_;
    /// The jobs last seen unfinished: only these may announce themselves.
    QSet<QString> unfinished_;
};

}  // namespace halo::app
