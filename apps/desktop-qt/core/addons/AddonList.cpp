#include "addons/AddonList.h"

#include "addons/AddonProtocol.h"

namespace halo::core::addons {

std::expected<QStringList, ReplaceRefusal> replaceAddon(const QStringList& own,
                                                        const QStringList& global,
                                                        const QStringList& builtIn,
                                                        const QString& oldUrl,
                                                        const QString& pasted) {
    const QString link = addonLinkFromPaste(pasted);
    if (!isHttpUrl(link)) {
        return std::unexpected(ReplaceRefusal::NotALink);
    }
    if (builtIn.contains(oldUrl)) {
        return std::unexpected(ReplaceRefusal::BuiltIn);
    }
    const qsizetype at = own.indexOf(oldUrl);
    if (at < 0) {
        return std::unexpected(ReplaceRefusal::NotInList);
    }
    if (link == oldUrl) {
        return own;
    }
    if (own.contains(link)) {
        return std::unexpected(ReplaceRefusal::AlreadyInstalled);
    }
    if (global.contains(link)) {
        return std::unexpected(ReplaceRefusal::AlreadyForEveryone);
    }
    QStringList next = own;
    next[at] = link;
    return next;
}

}  // namespace halo::core::addons
