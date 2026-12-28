#include "update/LinkScheme.h"
#include "update/Updater.h"

#include <QDir>
#include <QLoggingCategory>

#include <Velopack.hpp>

#include <exception>
#include <memory>
#include <optional>
#include <string>
#include <utility>

namespace halo::platform {

namespace {

Q_LOGGING_CATEGORY(lcUpdate, "halo.update")

/// Velopack's own log lines, in the app's log under `halo.update`: what it
/// does (info) and what goes wrong. Its debug and trace lines (every call it
/// answers, every allocation) are left out.
void logFromVelopack(void* /*userData*/, const char* level, const char* message) {
    const QLatin1StringView kind(level != nullptr ? level : "");
    const QString text = QString::fromUtf8(message != nullptr ? message : "");
    if (kind == QLatin1StringView("info")) {
        qCInfo(lcUpdate).noquote() << text;
    } else if (kind.startsWith(QLatin1StringView("warn")) ||
               kind.startsWith(QLatin1StringView("err"))) {
        qCWarning(lcUpdate).noquote() << text;
    }
}

core::Error updateError(const char* what, const std::exception& failure) {
    return {core::ErrorKind::Network,
            QStringLiteral("%1: %2").arg(QLatin1StringView(what), QString::fromUtf8(failure.what()))};
}

/// Velopack's description of a release, kept in an `UpdateOffer`.
struct OfferDetail {
    Velopack::UpdateInfo info;
};

const Velopack::UpdateInfo& infoOf(const UpdateOffer& offer) {
    return static_cast<const OfferDetail*>(offer.detail.get())->info;
}

/// Velopack's progress callback carries a pointer to the caller's function.
void reportProgress(void* userData, std::size_t progress) {
    const auto* const report = static_cast<std::function<void(int)>*>(userData);
    if (report != nullptr && *report) {
        (*report)(static_cast<int>(progress > 100 ? 100 : progress));
    }
}

/// A feed that is a GitHub repository is read through GitHub's releases; a
/// folder or another URL is read as a folder of release files.
std::unique_ptr<Velopack::UpdateManager> openManager(const QString& feed) {
    static const QString github = QStringLiteral("https://github.com/");
    if (feed.startsWith(github, Qt::CaseInsensitive)) {
        return std::make_unique<Velopack::UpdateManager>(
            std::make_unique<Velopack::GithubSource>(feed.toStdString()));
    }
    const QString source =
        feed.contains(QStringLiteral("://")) ? feed : QDir::toNativeSeparators(feed);
    return std::make_unique<Velopack::UpdateManager>(source.toUtf8().toStdString());
}

class VelopackUpdater final : public Updater {
public:
    explicit VelopackUpdater(const QString& feed) {
        if (feed.isEmpty()) {
            qCInfo(lcUpdate) << "no update feed is built in; updates are off";
            return;
        }
        // Velopack refuses a copy it did not install (a build folder): that
        // copy is never updated.
        try {
            manager_ = openManager(feed);
            installedVersion_ = QString::fromStdString(manager_->GetCurrentVersion());
        } catch (const std::exception& failure) {
            qCInfo(lcUpdate).noquote()
                << "updates are off for this copy:" << QString::fromUtf8(failure.what());
            manager_.reset();
        }
    }

    [[nodiscard]] bool available() const override { return manager_ != nullptr; }

    [[nodiscard]] QString installedVersion() const override { return installedVersion_; }

    [[nodiscard]] core::Result<std::optional<UpdateOffer>> check() override {
        if (!manager_) {
            return std::unexpected(unavailable());
        }
        try {
            std::optional<Velopack::UpdateInfo> info = manager_->CheckForUpdates();
            if (!info.has_value()) {
                return std::optional<UpdateOffer>{};
            }
            UpdateOffer offer;
            offer.version = QString::fromStdString(info->TargetFullRelease.Version);
            offer.bytes = static_cast<std::int64_t>(info->TargetFullRelease.Size);
            offer.detail = std::make_shared<const OfferDetail>(OfferDetail{std::move(*info)});
            return std::optional<UpdateOffer>{std::move(offer)};
        } catch (const std::exception& failure) {
            return std::unexpected(updateError("checking for updates failed", failure));
        }
    }

    [[nodiscard]] core::Result<void> download(const UpdateOffer& offer,
                                              const std::function<void(int)>& progress) override {
        if (!manager_ || !offer.detail) {
            return std::unexpected(unavailable());
        }
        try {
            // Velopack keeps the pointer only for the length of this call.
            std::function<void(int)> report = progress;
            manager_->DownloadUpdates(infoOf(offer), reportProgress, &report);
            return {};
        } catch (const std::exception& failure) {
            return std::unexpected(updateError("downloading the update failed", failure));
        }
    }

    [[nodiscard]] core::Result<void> restartInto(const UpdateOffer& offer) override {
        if (!manager_ || !offer.detail) {
            return std::unexpected(unavailable());
        }
        try {
            manager_->WaitExitThenApplyUpdates(infoOf(offer), /*silent=*/false, /*restart=*/true);
            return {};
        } catch (const std::exception& failure) {
            return std::unexpected(updateError("starting the updater failed", failure));
        }
    }

private:
    static core::Error unavailable() {
        return {core::ErrorKind::Unsupported,
                QStringLiteral("this copy of the app was not installed by its installer")};
    }

    std::unique_ptr<Velopack::UpdateManager> manager_;
    QString installedVersion_;
};

}  // namespace

std::unique_ptr<Updater> makeUpdater(const QString& feed) {
    return std::make_unique<VelopackUpdater>(feed);
}

void runInstallerHooks() {
    // The installer's shortcuts and uninstall entry are all the app needs,
    // but for the links it registered itself. A release downloaded earlier is
    // applied here, before the app starts.
    Velopack::VelopackApp::Build()
        .SetLogger(logFromVelopack, nullptr)
        .OnBeforeUninstall([](void* /*userData*/, const char* /*version*/) { removeLinkScheme(); })
        .Run();
}

}  // namespace halo::platform
