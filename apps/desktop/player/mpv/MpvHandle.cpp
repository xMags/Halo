#include "mpv/MpvHandle.h"

namespace halo::mpv {

std::shared_ptr<MpvHandle> MpvHandle::create(const std::shared_ptr<const MpvApi>& api,
                                             std::span<const Option> options, QString& error) {
    mpv_handle* handle = api->create();
    if (handle == nullptr) {
        error = QStringLiteral("mpv_create failed");
        return nullptr;
    }

    // Owning it from here on means every early return below cleans up.
    auto owner = std::make_shared<MpvHandle>(Key{}, api, handle);

    for (const auto& [name, value] : options) {
        const int status = api->setOptionString(handle, name, value);
        if (status < 0) {
            error = QStringLiteral("mpv option %1=%2 rejected: %3")
                        .arg(QString::fromLatin1(name), QString::fromLatin1(value),
                             QString::fromUtf8(api->errorString(status)));
            return nullptr;
        }
    }

    const int status = api->initialize(handle);
    if (status < 0) {
        error = QStringLiteral("mpv_initialize failed: %1")
                    .arg(QString::fromUtf8(api->errorString(status)));
        return nullptr;
    }
    return owner;
}

MpvHandle::MpvHandle(Key, std::shared_ptr<const MpvApi> api, mpv_handle* handle) noexcept
    : api_(std::move(api)), handle_(handle) {}

MpvHandle::~MpvHandle() {
    api_->terminateDestroy(handle_);
}

}  // namespace halo::mpv
