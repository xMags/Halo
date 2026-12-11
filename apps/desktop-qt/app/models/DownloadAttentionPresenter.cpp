#include "models/DownloadAttentionPresenter.h"

#include "downloads/DownloadAttention.h"
#include "models/DownloadsModel.h"

#include <QGuiApplication>

#include <algorithm>
#include <utility>

namespace halo::app {

DownloadAttentionPresenter::DownloadAttentionPresenter(DownloadsModel& downloads,
                                                       platform::AppWindow& window,
                                                       QObject* parent)
    : QObject(parent), downloads_(downloads), window_(window) {}

DownloadAttentionPresenter::~DownloadAttentionPresenter() = default;

void DownloadAttentionPresenter::attach(std::unique_ptr<platform::AttentionSurface> surface) {
    if (surface_ || !surface) {
        return;
    }
    surface_ = std::move(surface);
    // What is unfinished now is what may announce itself later.
    static_cast<void>(core::downloads::takeNewlyFinished(downloads_.records(), unfinished_));
    surface_->showProgress(core::downloads::summarizeTaskbarProgress(downloads_.records()));
    connect(&downloads_, &DownloadsModel::recordsChanged, this,
            &DownloadAttentionPresenter::refresh);
    connect(surface_.get(), &platform::AttentionSurface::notificationActivated, this,
            &DownloadAttentionPresenter::answer);
}

void DownloadAttentionPresenter::refresh() {
    const QList<core::downloads::Record>& records = downloads_.records();
    surface_->showProgress(core::downloads::summarizeTaskbarProgress(records));
    const QStringList finished = core::downloads::takeNewlyFinished(records, unfinished_);
    if (finished.isEmpty() || QGuiApplication::applicationState() == Qt::ApplicationActive) {
        return;
    }
    for (const QString& jobId : finished) {
        const auto record = std::ranges::find(records, jobId, &core::downloads::Record::jobId);
        if (record != records.end()) {
            surface_->notify(core::downloads::readyToWatchToastXml(
                core::downloads::notificationTitle(*record), jobId));
        }
    }
}

void DownloadAttentionPresenter::answer(const QString& arguments) {
    const auto asked = core::downloads::parseToastArguments(arguments);
    if (!asked.has_value()) {
        return;
    }
    window_.bringForward();
    if (asked->play) {
        emit playRequested(asked->jobId);
        return;
    }
    emit downloadsRequested();
}

}  // namespace halo::app
