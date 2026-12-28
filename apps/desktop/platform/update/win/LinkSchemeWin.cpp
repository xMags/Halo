#include "update/LinkScheme.h"

#include <QDir>
#include <QSettings>

namespace halo::platform {

namespace {

QString schemeKey(const QString& handlers) {
    return handlers + QStringLiteral("\\halo");
}

}  // namespace

QString userLinkHandlers() {
    return QStringLiteral(R"(HKEY_CURRENT_USER\Software\Classes)");
}

void registerLinkScheme(const QString& executable, const QString& handlers) {
    // One argument, so that nothing in a link is read as another option.
    const QString command = QStringLiteral("\"%1\" \"--link=%2\"")
                                .arg(QDir::toNativeSeparators(executable), QStringLiteral("%1"));
    const QString commandKey = QStringLiteral("shell/open/command/Default");

    QSettings scheme(schemeKey(handlers), QSettings::NativeFormat);
    if (scheme.value(commandKey).toString() == command) {
        return;
    }
    scheme.setValue(QStringLiteral("Default"), QStringLiteral("URL:Halo"));
    // Its presence is what tells Windows that this is a kind of link.
    scheme.setValue(QStringLiteral("URL Protocol"), QString());
    scheme.setValue(commandKey, command);
}

void removeLinkScheme(const QString& handlers) {
    QSettings registered(handlers, QSettings::NativeFormat);
    registered.remove(QStringLiteral("halo"));
}

}  // namespace halo::platform
