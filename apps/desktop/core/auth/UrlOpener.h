#pragma once

#include <QUrl>

namespace halo::core {

/// Opens a link in the person's default browser. The platform call lives in
/// the application; the sign-in code only asks.
class UrlOpener {
public:
    UrlOpener() = default;
    UrlOpener(const UrlOpener&) = delete;
    UrlOpener& operator=(const UrlOpener&) = delete;
    virtual ~UrlOpener() = default;

    /// Whether the browser accepted the link.
    [[nodiscard]] virtual bool open(const QUrl& url) = 0;
};

}  // namespace halo::core
