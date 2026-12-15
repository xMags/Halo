#include "window/generic/CaptionLayout.h"

#include <QVariant>

#if defined(HALO_CAPTION_LAYOUT_PORTAL)
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVariant>
#endif

#include <optional>

namespace halo::platform {

namespace {

/// The buttons `part` names, in its order, after those already in `into`.
void appendButtons(QStringList& into, const QString& part) {
    for (const QString& raw : part.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
        const QString name = raw.trimmed();
        const bool known = name == QStringLiteral("minimize") ||
                           name == QStringLiteral("maximize") || name == QStringLiteral("close");
        if (known && !into.contains(name)) {
            into.append(name);
        }
    }
}

#if defined(HALO_CAPTION_LAYOUT_PORTAL)
/// The portal's answer for one setting, as text: none when it has none.
std::optional<QString> readPortalSetting(const QString& method) {
    constexpr int kTimeoutMs = 500;
    QDBusMessage call = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.portal.Desktop"),
        QStringLiteral("/org/freedesktop/portal/desktop"),
        QStringLiteral("org.freedesktop.portal.Settings"), method);
    call << QStringLiteral("org.gnome.desktop.wm.preferences") << QStringLiteral("button-layout");
    const QDBusMessage reply = QDBusConnection::sessionBus().call(call, QDBus::Block, kTimeoutMs);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty()) {
        return std::nullopt;
    }
    // `ReadOne` answers a variant; the older `Read`, a variant in a variant.
    QVariant value = reply.arguments().constFirst();
    while (value.userType() == qMetaTypeId<QDBusVariant>()) {
        value = value.value<QDBusVariant>().variant();
    }
    if (value.userType() != QMetaType::QString) {
        return std::nullopt;
    }
    return value.toString();
}
#endif

}  // namespace

CaptionLayout parseCaptionLayout(const QString& buttonLayout) {
    const qsizetype colon = buttonLayout.indexOf(QLatin1Char(':'));
    const QString start = colon < 0 ? QString() : buttonLayout.left(colon);
    const QString end = colon < 0 ? buttonLayout : buttonLayout.mid(colon + 1);

    CaptionLayout layout;
    layout.buttons.clear();
    appendButtons(layout.buttons, start);
    layout.leading = !layout.buttons.isEmpty();
    appendButtons(layout.buttons, end);
    return layout;
}

CaptionLayout readCaptionLayout() {
#if defined(HALO_CAPTION_LAYOUT_PORTAL)
    // `ReadOne` is the portal's current method; older portals have only `Read`.
    for (const QString& method : {QStringLiteral("ReadOne"), QStringLiteral("Read")}) {
        if (const std::optional<QString> value = readPortalSetting(method)) {
            return parseCaptionLayout(*value);
        }
    }
#endif
    return {};
}

}  // namespace halo::platform
