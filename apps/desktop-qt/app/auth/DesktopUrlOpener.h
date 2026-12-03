#pragma once

#include "auth/UrlOpener.h"

#include <QDesktopServices>

namespace halo::app {

/// Opens links in the person's default browser.
class DesktopUrlOpener final : public core::UrlOpener {
public:
    [[nodiscard]] bool open(const QUrl& url) override { return QDesktopServices::openUrl(url); }
};

}  // namespace halo::app
