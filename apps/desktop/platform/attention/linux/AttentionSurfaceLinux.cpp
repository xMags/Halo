#include "attention/AttentionSurface.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QXmlStreamReader>
#include <QtGlobal>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <utility>

namespace halo::platform {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

const QString kNotifications = u"org.freedesktop.Notifications"_s;
const QString kNotificationsPath = u"/org/freedesktop/Notifications"_s;
/// The key the notification servers give a click on the notification itself.
const QString kDefaultAction = u"default"_s;

/// A notification, read back from the toast XML the app writes
/// (`readyToWatchToastXml`): its lines, what a click on it carries, and its
/// buttons with what each carries.
struct Notice {
    QString summary;
    QString body;
    QString launch;
    QList<std::pair<QString, QString>> actions;  // label, arguments
};

/// Empty for XML that is not a toast.
std::optional<Notice> readToast(const QString& toastXml) {
    Notice notice;
    QStringList lines;
    bool sawToast = false;
    QXmlStreamReader xml(toastXml);
    while (!xml.atEnd()) {
        if (xml.readNext() != QXmlStreamReader::StartElement) {
            continue;
        }
        const auto name = xml.name();
        if (name == u"toast") {
            sawToast = true;
            notice.launch = xml.attributes().value(u"launch").toString();
        } else if (name == u"text") {
            lines.append(xml.readElementText());
        } else if (name == u"action") {
            notice.actions.append({xml.attributes().value(u"content").toString(),
                                   xml.attributes().value(u"arguments").toString()});
        }
    }
    if (xml.hasError() || !sawToast || lines.isEmpty()) {
        return std::nullopt;
    }
    notice.summary = lines.takeFirst();
    notice.body = lines.join(u'\n');
    return notice;
}

QString escapeMarkup(const QString& text) {
    QString escaped = text;
    escaped.replace(u'&', u"&amp;"_s).replace(u'<', u"&lt;"_s).replace(u'>', u"&gt;"_s);
    return escaped;
}

/// The desktop's notifications (`org.freedesktop.Notifications`), and the
/// progress on the app's dock icon (`com.canonical.Unity.LauncherEntry`, read
/// by Ubuntu's dock, KDE's task manager and others). A desktop without either
/// shows nothing, and the app goes on.
///
/// A click arrives as `ActionInvoked`; on Wayland the server sends an
/// activation token just before it, which is handed to the window through
/// `XDG_ACTIVATION_TOKEN` so bringing the window forward is allowed.
class LinuxAttentionSurface final : public AttentionSurface {
    Q_OBJECT

public:
    explicit LinuxAttentionSurface(AttentionIdentity identity)
        : identity_(std::move(identity)),
          launcherUri_(u"application://"_s + identity_.appId + u".desktop"_s),
          launcherPath_(u"/com/canonical/unity/launcherentry/"_s +
                        QString::number(qHash(identity_.appId))) {
        if (!identity_.notifications) {
            return;
        }
        auto bus = QDBusConnection::sessionBus();
        bus.connect(kNotifications, kNotificationsPath, kNotifications, u"ActionInvoked"_s, this,
                    SLOT(onActionInvoked(uint, QString)));
        bus.connect(kNotifications, kNotificationsPath, kNotifications, u"ActivationToken"_s, this,
                    SLOT(onActivationToken(uint, QString)));
        bus.connect(kNotifications, kNotificationsPath, kNotifications,
                    u"NotificationClosed"_s, this, SLOT(onNotificationClosed(uint, uint)));
        readCapabilities();
    }

    ~LinuxAttentionSurface() override {
        // The dock keeps the last progress it was sent.
        if (shownPermille_.has_value()) {
            sendProgress(false, 0.0);
        }
    }

    void showProgress(const core::downloads::TaskbarProgress& progress) override {
        // The dock has no paused, failed or running-without-a-value bar:
        // paused work keeps its bar, the others show none.
        const bool visible = (progress.state == core::downloads::TaskbarState::Normal ||
                              progress.state == core::downloads::TaskbarState::Paused) &&
                             progress.total > 0;
        const std::optional<int> permille =
            visible ? std::optional<int>(static_cast<int>(std::lround(
                          1000.0 * static_cast<double>(std::min(progress.completed, progress.total)) /
                          static_cast<double>(progress.total))))
                    : std::nullopt;
        // Sent only when the bar moves a step: the records change with
        // every chunk downloaded.
        if (permille == shownPermille_) {
            return;
        }
        shownPermille_ = permille;
        sendProgress(permille.has_value(), permille.value_or(0) / 1000.0);
    }

    void notify(const QString& toastXml) override {
        if (!identity_.notifications) {
            return;
        }
        const std::optional<Notice> notice = readToast(toastXml);
        if (!notice.has_value()) {
            return;
        }
        QStringList actions;
        QHash<QString, QString> answers;
        if (!notice->launch.isEmpty()) {
            actions << kDefaultAction << QString();
            answers.insert(kDefaultAction, notice->launch);
        }
        for (qsizetype index = 0; index < notice->actions.size(); ++index) {
            const QString key = u"action-"_s + QString::number(index);
            actions << key << notice->actions.at(index).first;
            answers.insert(key, notice->actions.at(index).second);
        }
        QVariantMap hints;
        // Filed under the app's launcher: its name and icon in the list.
        hints.insert(u"desktop-entry"_s, identity_.appId);
        hints.insert(u"category"_s, u"transfer.complete"_s);

        auto message = QDBusMessage::createMethodCall(kNotifications, kNotificationsPath,
                                                      kNotifications, u"Notify"_s);
        message << identity_.displayName << uint{0} << identity_.appId << notice->summary
                << (bodyMarkup_ ? escapeMarkup(notice->body) : notice->body) << actions << hints
                << int{-1};
        auto* call = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message),
                                                 this);
        connect(call, &QDBusPendingCallWatcher::finished, this,
                [this, answers](QDBusPendingCallWatcher* finished) {
                    const QDBusPendingReply<uint> reply = *finished;
                    finished->deleteLater();
                    if (!reply.isError()) {
                        answers_.insert(reply.value(), answers);
                    }
                });
    }

private slots:
    void onActivationToken(uint id, const QString& token) {
        if (answers_.contains(id) && !token.isEmpty()) {
            qputenv("XDG_ACTIVATION_TOKEN", token.toUtf8());
        }
    }

    void onActionInvoked(uint id, const QString& key) {
        const auto notification = answers_.constFind(id);
        if (notification == answers_.cend()) {
            return;
        }
        const QString arguments = notification->value(key);
        if (!arguments.isEmpty()) {
            emit notificationActivated(arguments);
        }
    }

    void onNotificationClosed(uint id, uint /*reason*/) { answers_.remove(id); }

private:
    void readCapabilities() {
        auto message = QDBusMessage::createMethodCall(kNotifications, kNotificationsPath,
                                                      kNotifications, u"GetCapabilities"_s);
        auto* call = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message),
                                                 this);
        connect(call, &QDBusPendingCallWatcher::finished, this,
                [this](QDBusPendingCallWatcher* finished) {
                    const QDBusPendingReply<QStringList> reply = *finished;
                    finished->deleteLater();
                    bodyMarkup_ = !reply.isError() && reply.value().contains(u"body-markup"_s);
                });
    }

    void sendProgress(bool visible, double value) const {
        auto signal = QDBusMessage::createSignal(launcherPath_, u"com.canonical.Unity.LauncherEntry"_s,
                                                 u"Update"_s);
        QVariantMap properties;
        properties.insert(u"progress-visible"_s, visible);
        properties.insert(u"progress"_s, value);
        signal << launcherUri_ << properties;
        static_cast<void>(QDBusConnection::sessionBus().send(signal));
    }

    AttentionIdentity identity_;
    QString launcherUri_;
    QString launcherPath_;
    /// Whether the server reads markup in a notification's body, so text
    /// from a title is escaped for it.
    bool bodyMarkup_ = false;
    /// The bar on the dock in thousandths; empty while it shows none.
    std::optional<int> shownPermille_;
    /// What each shown notification's clicks carry, by its id.
    QHash<uint, QHash<QString, QString>> answers_;
};

}  // namespace

std::unique_ptr<AttentionSurface> makeAttentionSurface(QWindow& /*window*/,
                                                       AttentionIdentity identity) {
    return std::make_unique<LinuxAttentionSurface>(std::move(identity));
}

}  // namespace halo::platform

#include "AttentionSurfaceLinux.moc"
