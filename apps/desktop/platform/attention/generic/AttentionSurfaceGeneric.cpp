#include "attention/AttentionSurface.h"

#include <QWindow>

namespace halo::platform {

namespace {

/// Nothing outside the window yet on other systems.
class GenericAttentionSurface final : public AttentionSurface {
public:
    using AttentionSurface::AttentionSurface;

    void showProgress(const core::downloads::TaskbarProgress& /*progress*/) override {}
    void notify(const QString& /*toastXml*/) override {}
};

}  // namespace

std::unique_ptr<AttentionSurface> makeAttentionSurface(QWindow& /*window*/,
                                                       AttentionIdentity /*identity*/) {
    return std::make_unique<GenericAttentionSurface>();
}

}  // namespace halo::platform
