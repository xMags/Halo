#include "process/SleepInhibitor.h"

#include <QtGlobal>

#ifdef Q_OS_WIN
#include <windows.h>
#elif defined(Q_OS_LINUX)
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QObject>
#include <QString>

#include <cstdint>
#include <optional>
#include <utility>
#endif

namespace halo::platform {

namespace {

#ifdef Q_OS_WIN

/// `ES_CONTINUOUS` keeps the request until it is withdrawn or the thread
/// ends, so it is made and withdrawn by the same (GUI) thread.
class WindowsSleepInhibitor final : public SleepInhibitor {
public:
    ~WindowsSleepInhibitor() override { hold(false); }

    void hold(bool awake) override {
        if (awake == held_) {
            return;
        }
        held_ = awake;
        SetThreadExecutionState(awake ? (ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED)
                                      : ES_CONTINUOUS);
    }

private:
    bool held_ = false;
};

#elif defined(Q_OS_LINUX)

/// Holds the session's idle state through the desktop's screen saver service
/// (`org.freedesktop.ScreenSaver`, kept by GNOME, KDE and others): while
/// held, the screen neither dims, blanks nor locks, and the session does not
/// suspend for being idle. The service ties a hold to this process's bus
/// connection, so a crash releases it too.
///
/// The calls are asynchronous, so a slow service never stalls the window. A
/// hold released while its request is still out is withdrawn once the
/// request's cookie arrives. Without the service, holding does nothing.
class ScreenSaverInhibitor final : public SleepInhibitor {
public:
    explicit ScreenSaverInhibitor(QString service) : service_(std::move(service)) {}

    ~ScreenSaverInhibitor() override {
        // A request still out would be answered after this is gone, and its
        // hold kept until the app ends: its answer is waited for (no longer
        // than the request's own short timeout) and given back.
        if (pending_.has_value()) {
            pending_->waitForFinished();
            const QDBusPendingReply<std::uint32_t> reply = *pending_;
            if (!reply.isError()) {
                cookie_ = reply.value();
            }
        }
        // Sent without waiting for an answer; the connection's end would
        // release it as well.
        if (cookie_.has_value()) {
            static_cast<void>(QDBusConnection::sessionBus().send(unInhibit(*cookie_)));
        }
    }

    void hold(bool awake) override {
        wanted_ = awake;
        settle();
    }

private:
    static constexpr const char* kInterface = "org.freedesktop.ScreenSaver";
    static constexpr const char* kPath = "/org/freedesktop/ScreenSaver";
    /// Short, so a service that does not answer never holds up the app's end.
    static constexpr int kRequestTimeoutMs = 2000;

    [[nodiscard]] QDBusMessage call(const QString& method) const {
        return QDBusMessage::createMethodCall(service_, QString::fromLatin1(kPath),
                                              QString::fromLatin1(kInterface), method);
    }

    [[nodiscard]] QDBusMessage unInhibit(std::uint32_t cookie) const {
        auto message = call(QStringLiteral("UnInhibit"));
        message << cookie;
        return message;
    }

    /// Brings the service in line with `wanted_`, one request at a time.
    void settle() {
        if (pending_.has_value()) {
            return;
        }
        auto bus = QDBusConnection::sessionBus();
        if (!bus.isConnected()) {
            return;
        }
        if (!wanted_ && cookie_.has_value()) {
            static_cast<void>(bus.send(unInhibit(*cookie_)));
            cookie_.reset();
            return;
        }
        if (!wanted_ || cookie_.has_value()) {
            return;
        }
        auto message = call(QStringLiteral("Inhibit"));
        message << QStringLiteral("Halo") << QStringLiteral("Playing a video");
        pending_ = bus.asyncCall(message, kRequestTimeoutMs);
        auto* watcher = new QDBusPendingCallWatcher(*pending_, &context_);
        QObject::connect(watcher, &QDBusPendingCallWatcher::finished, &context_,
                         [this](QDBusPendingCallWatcher* call) {
                             const QDBusPendingReply<std::uint32_t> reply = *call;
                             call->deleteLater();
                             pending_.reset();
                             if (reply.isError()) {
                                 // No service: nothing to hold with; asked
                                 // again at the next change.
                                 return;
                             }
                             cookie_ = reply.value();
                             settle();
                         });
    }

    QString service_;
    /// Owns the reply watchers: they and their callbacks end with this.
    QObject context_;
    bool wanted_ = false;
    /// The Inhibit request still out, if any.
    std::optional<QDBusPendingCall> pending_;
    std::optional<std::uint32_t> cookie_;
};

#else

class NoSleepInhibitor final : public SleepInhibitor {
public:
    void hold(bool) override {}
};

#endif

}  // namespace

std::unique_ptr<SleepInhibitor> createSleepInhibitor() {
#ifdef Q_OS_WIN
    return std::make_unique<WindowsSleepInhibitor>();
#elif defined(Q_OS_LINUX)
    return createScreenSaverInhibitor(QStringLiteral("org.freedesktop.ScreenSaver"));
#else
    return std::make_unique<NoSleepInhibitor>();
#endif
}

#ifdef Q_OS_LINUX
std::unique_ptr<SleepInhibitor> createScreenSaverInhibitor(const QString& service) {
    return std::make_unique<ScreenSaverInhibitor>(service);
}
#endif

}  // namespace halo::platform
