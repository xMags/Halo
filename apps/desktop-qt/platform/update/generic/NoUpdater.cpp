#include "update/Updater.h"

namespace halo::platform {

namespace {

/// Other systems update the app through their own package manager.
class NoUpdater final : public Updater {
public:
    [[nodiscard]] bool available() const override { return false; }

    [[nodiscard]] QString installedVersion() const override { return {}; }

    [[nodiscard]] core::Result<std::optional<UpdateOffer>> check() override {
        return std::unexpected(unsupported());
    }

    [[nodiscard]] core::Result<void> download(
        const UpdateOffer& /*offer*/, const std::function<void(int)>& /*progress*/) override {
        return std::unexpected(unsupported());
    }

    [[nodiscard]] core::Result<void> restartInto(const UpdateOffer& /*offer*/) override {
        return std::unexpected(unsupported());
    }

private:
    static core::Error unsupported() {
        return {core::ErrorKind::Unsupported,
                QStringLiteral("this system updates the app through its package manager")};
    }
};

}  // namespace

std::unique_ptr<Updater> makeUpdater(const QString& /*feed*/) {
    return std::make_unique<NoUpdater>();
}

void runInstallerHooks() {}

}  // namespace halo::platform
