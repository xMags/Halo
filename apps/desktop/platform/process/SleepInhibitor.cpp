#include "process/SleepInhibitor.h"

#include <QtGlobal>

#ifdef Q_OS_WIN
#include <windows.h>
#elif defined(Q_OS_LINUX)
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QObject>
#include <QString>

#include <cstdint>
#include <optional>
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
    ~ScreenSaverInhibitor() override {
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
    static constexpr const char* kService = "org.freedesktop.ScreenSaver";
    static constexpr const char* kPath = "/org/freedesktop/ScreenSaver";

    static QDBusMessage unInhibit(std::uint32_t cookie) {
        auto message = QDBusMessage::createMethodCall(QString::fromLatin1(kService),
                                                      QString::fromLatin1(kPath),
                                                      QString::fromLatin1(kService),
                                                      QStringLiteral("UnInhibit"));
        message << cookie;
        return message;
    }

    /// Brings the service in line with `wanted_`, one request at a time.
    void settle() {
        if (pending_) {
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
        auto message = QDBusMessage::createMethodCall(
            QString::fromLatin1(kService), QString::fromLatin1(kPath),
            QString::fromLatin1(kService), QStringLiteral("Inhibit"));
        message << QStringLiteral("Halo") << QStringLiteral("Playing a video");
        pending_ = true;
        auto* watcher = new QDBusPendingCallWatcher(bus.asyncCall(message), &context_);
        QObject::connect(watcher, &QDBusPendingCallWatcher::finished, &context_,
                         [this](QDBusPendingCallWatcher* call) {
                             const QDBusPendingReply<std::uint32_t> reply = *call;
                             call->deleteLater();
                             pending_ = false;
                             if (reply.isError()) {
                                 // No service: nothing to hold with; asked
                                 // again at the next change.
                                 return;
                             }
                             cookie_ = reply.value();
                             settle();
                         });
    }

    /// Owns the reply watchers: they and their callbacks end with this.
    QObject context_;
    bool wanted_ = false;
    bool pending_ = false;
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
    return std::make_unique<ScreenSaverInhibitor>();
#else
    return std::make_unique<NoSleepInhibitor>();
#endif
}

}  // namespace halo::platform
