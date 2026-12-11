#pragma once

#include <QString>
#include <QStringList>

#include <expected>

namespace halo::core::addons {

/// Why a pasted link cannot take an add-on's place.
enum class ReplaceRefusal {
    /// Not an http(s) address (an install link is read as one first).
    NotALink,
    /// The add-on being changed is no longer in the list.
    NotInList,
    /// One of the add-ons every list carries: it stays as it is.
    BuiltIn,
    /// The new address is already another entry of the list.
    AlreadyInstalled,
    /// The new address is installed for everyone.
    AlreadyForEveryone,
};

/// The viewer's own add-on list with `pasted` in place of `oldUrl`, keeping
/// its position. `own` is the list as saved, `global` the addresses installed
/// for everyone that this viewer can see, and `builtIn` the add-ons every
/// list carries. The same address as before gives the list back unchanged.
[[nodiscard]] std::expected<QStringList, ReplaceRefusal> replaceAddon(const QStringList& own,
                                                                      const QStringList& global,
                                                                      const QStringList& builtIn,
                                                                      const QString& oldUrl,
                                                                      const QString& pasted);

}  // namespace halo::core::addons
