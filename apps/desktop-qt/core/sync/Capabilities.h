#pragma once

#include <QJsonObject>

namespace halo::core {

/// What a server offers beyond the shared contract (`GET /capabilities`). A
/// server that has no such route offers none of it.
struct Capabilities {
    /// People search and person pages.
    bool people = false;
    /// IMDb and TVDB link lookups.
    bool lookup = false;
    /// Pasted magnets, through the server's debrid account.
    bool magnets = false;
    /// While magnets are offered: only cached files are added.
    bool magnetsCachedOnly = true;

    friend bool operator==(const Capabilities&, const Capabilities&) = default;
};

/// Reads the answer; an older server has no `magnets` at all, which reads as
/// off. The empty object (a 404) offers nothing.
[[nodiscard]] Capabilities readCapabilities(const QJsonObject& answer);

}  // namespace halo::core
