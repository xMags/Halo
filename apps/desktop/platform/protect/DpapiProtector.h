#pragma once

#include "downloads/DataProtector.h"

namespace halo::platform {

/// Windows DPAPI: sealed for the current user on this machine.
class DpapiProtector final : public core::downloads::DataProtector {
public:
    [[nodiscard]] std::optional<QByteArray> protect(QByteArrayView plain) const override;
    [[nodiscard]] std::optional<QByteArray> unprotect(QByteArrayView sealed) const override;
};

}  // namespace halo::platform
