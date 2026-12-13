#include "update/OldAppNotice.h"

#include <QLoggingCategory>
#include <QMetaObject>
#include <QSettings>

#include <utility>

namespace halo::app {

namespace {

Q_LOGGING_CATEGORY(lcOldApp, "halo.update.oldapp")

const QString kAskedKey = QStringLiteral("update/oldAppAsked");
/// Set while an uninstall started here may still remove the old app: its
/// data goes once the app is gone, also when that is noticed at a later
/// start.
const QString kUninstallKey = QStringLiteral("update/oldAppUninstalling");

}  // namespace

OldAppNotice::OldAppNotice(QSettings& settings, Platform platform, Options options, QObject* parent)
    : QObject(parent),
      settings_(settings),
      platform_(std::move(platform)),
      options_(options),
      asked_(settings.value(kAskedKey, false).toBool()) {
    install_ = platform_.find();
    poll_.setInterval(options_.pollEvery);
    connect(&poll_, &QTimer::timeout, this, &OldAppNotice::watchUninstall);

    if (!settings_.value(kUninstallKey, false).toBool()) {
        return;
    }
    if (install_.has_value()) {
        // The uninstall started last time did not remove it: the person
        // kept it, and its data stays with it.
        setUninstallStarted(false);
        return;
    }
    startCleanup();
}

OldAppNotice::~OldAppNotice() {
    poll_.stop();
    if (worker_.joinable()) {
        worker_.join();
    }
}

void OldAppNotice::refresh() {
    std::optional<platform::OldInstall> found = platform_.find();
    const bool same = found.has_value() == install_.has_value() &&
                      (!found || (found->version == install_->version &&
                                  found->uninstaller == install_->uninstaller));
    if (same) {
        return;
    }
    install_ = std::move(found);
    emit changed();
}

void OldAppNotice::markAsked() {
    if (asked_) {
        return;
    }
    asked_ = true;
    settings_.setValue(kAskedKey, true);
    emit changed();
}

bool OldAppNotice::uninstall() {
    if (!install_) {
        return false;
    }
    const core::Result<void> started = platform_.uninstall(*install_);
    if (!started) {
        qCInfo(lcOldApp).noquote() << core::describe(started.error());
        return false;
    }
    setUninstallStarted(true);
    pollUntil_ = std::chrono::steady_clock::now() + options_.pollFor;
    poll_.start();
    return true;
}

void OldAppNotice::watchUninstall() {
    refresh();
    if (!install_.has_value()) {
        poll_.stop();
        startCleanup();
        return;
    }
    if (std::chrono::steady_clock::now() >= pollUntil_) {
        // The uninstaller was closed without removing it.
        poll_.stop();
        setUninstallStarted(false);
    }
}

void OldAppNotice::startCleanup() {
    if (worker_.joinable() || !platform_.clean) {
        return;
    }
    qCInfo(lcOldApp) << "the old app is gone; removing its downloads and data";
    // The worker reads only its own copy of the cleaner. Its report is
    // queued to this object, which outlives the worker (the destructor joins
    // it); a report still queued then is dropped with the object.
    worker_ = std::thread([this, clean = platform_.clean]() {
        const bool complete = clean();
        QMetaObject::invokeMethod(
            this, [this, complete]() { finishCleanup(complete); }, Qt::QueuedConnection);
    });
}

void OldAppNotice::finishCleanup(bool complete) {
    if (worker_.joinable()) {
        worker_.join();
    }
    if (complete) {
        setUninstallStarted(false);
    } else {
        // Something was in use; the next start tries again.
        qCWarning(lcOldApp) << "some of the old app's files could not be removed yet";
    }
    emit cleanedUp(complete);
}

void OldAppNotice::setUninstallStarted(bool started) {
    if (started) {
        settings_.setValue(kUninstallKey, true);
    } else {
        settings_.remove(kUninstallKey);
    }
}

}  // namespace halo::app
