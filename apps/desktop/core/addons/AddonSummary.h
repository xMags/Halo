#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace halo::core::addons {

/// What an add-on adds, read from the facts its manifest must declare (its
/// resources, types and catalogs), never from its free-text description,
/// which add-ons fill with anything from a provider list to a settings dump.
struct AddonSummary {
    /// What it adds, in a fixed order: "catalog", "meta", "stream",
    /// "subtitles". Resources Halo does not use are left out.
    QStringList kinds;
    /// What it is for, from its types: "Movies and series",
    /// "Movies, series, anime and more". Empty when it names none.
    QString forLine;
    /// The catalogs that can be browsed as rows (none needing a search word
    /// or another required extra), each name once.
    QStringList catalogNames;
    /// How many such catalogs there are, a name shared by a movie and a
    /// series catalog counting twice, as Home shows two rows.
    int catalogCount = 0;
};

[[nodiscard]] AddonSummary summarizeAddon(const QJsonObject& manifest);

}  // namespace halo::core::addons
