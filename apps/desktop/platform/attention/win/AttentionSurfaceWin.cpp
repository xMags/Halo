#include "attention/AttentionSurface.h"

#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QMetaObject>
#include <QPointer>
#include <QWindow>

#include <windows.h>

#include <shobjidl_core.h>

#include <winrt/Windows.Data.Xml.Dom.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.UI.Notifications.h>

#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <utility>

namespace halo::platform {

namespace {

namespace Notifications = winrt::Windows::UI::Notifications;
using core::downloads::TaskbarProgress;
using core::downloads::TaskbarState;

/// Enough for a long session's finished downloads to stay clickable: a
/// notification's click reaches the app only while its object is alive.
constexpr std::size_t kKeptNotifications = 16;

TBPFLAG taskbarFlag(TaskbarState state) {
    switch (state) {
    case TaskbarState::Indeterminate:
        return TBPF_INDETERMINATE;
    case TaskbarState::Normal:
        return TBPF_NORMAL;
    case TaskbarState::Paused:
        return TBPF_PAUSED;
    case TaskbarState::Error:
        return TBPF_ERROR;
    case TaskbarState::None:
        break;
    }
    return TBPF_NOPROGRESS;
}

bool setString(HKEY key, const wchar_t* name, const std::wstring& value) {
    const auto bytes = static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t));
    // The registry takes the text as bytes.
    return RegSetValueExW(key, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()),
                          bytes) == ERROR_SUCCESS;
}

/// Writes the executable's own icon to `path` as a PNG, for the system to show
/// beside the app's notifications. False when it could not.
bool writeOwnIcon(const QString& path) {
    if (path.isEmpty()) {
        return false;
    }
    // The resource the .rc file names, at the largest size it holds.
    HANDLE const loaded =
        LoadImageW(GetModuleHandleW(nullptr), L"IDI_ICON1", IMAGE_ICON, 256, 256, LR_DEFAULTCOLOR);
    if (loaded == nullptr) {
        return false;
    }
    HICON const icon = static_cast<HICON>(loaded);
    const QImage image = QImage::fromHICON(icon);
    DestroyIcon(icon);
    return !image.isNull() && QDir().mkpath(QFileInfo(path).absolutePath()) &&
           image.save(path, "PNG");
}

/// An unpackaged app is known to the notification system by an app id with a
/// name and an icon under the user's classes; this writes the app's.
bool registerIdentity(const AttentionIdentity& identity) {
    const std::wstring subkey =
        L"Software\\Classes\\AppUserModelId\\" + identity.appId.toStdWString();
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, subkey.c_str(), 0, nullptr, 0, KEY_SET_VALUE, nullptr,
                        &key, nullptr) != ERROR_SUCCESS) {
        return false;
    }
    bool named = setString(key, L"DisplayName", identity.displayName.toStdWString());
    if (named && writeOwnIcon(identity.iconPath)) {
        named = setString(key, L"IconUri",
                          QDir::toNativeSeparators(identity.iconPath).toStdWString());
    }
    RegCloseKey(key);
    return named;
}

/// Carries a click from the notification system's thread to the GUI thread.
/// Read and cleared on the GUI thread only; the surface clears it as it goes,
/// and it is deleted from the GUI thread's event loop.
class Relay final : public QObject {
public:
    AttentionSurface* target = nullptr;
};

class WinAttentionSurface final : public AttentionSurface {
public:
    WinAttentionSurface(QWindow& window, const AttentionIdentity& identity)
        : window_(&window),
          relay_(new Relay,  // NOLINT(cppcoreguidelines-owning-memory): owned by relay_
                 [](Relay* relay) { relay->deleteLater(); }) {
        relay_->target = this;
        if (!identity.notifications || identity.appId.isEmpty() || !registerIdentity(identity)) {
            return;
        }
        try {
            notifier_ = Notifications::ToastNotificationManager::CreateToastNotifier(
                winrt::hstring(identity.appId.toStdWString()));
        } catch (...) {
            // Notifications are a courtesy: without them downloads still finish.
            notifier_ = nullptr;
        }
    }

    WinAttentionSurface(const WinAttentionSurface&) = delete;
    WinAttentionSurface& operator=(const WinAttentionSurface&) = delete;

    ~WinAttentionSurface() override {
        relay_->target = nullptr;
        // The window may be gone already: the app tears it down first.
        if (taskbar_ && window_) {
            static_cast<void>(taskbar_->SetProgressState(handle(), TBPF_NOPROGRESS));
        }
    }

    void showProgress(const TaskbarProgress& progress) override {
        if (!window_ || (shown_.has_value() && *shown_ == progress)) {
            return;
        }
        if (!taskbar_ && !makeTaskbar()) {
            return;
        }
        const HWND window = handle();
        // Remembered only once the button took it: one that did not exist
        // yet (the window not shown) gets it with the next change.
        if (FAILED(taskbar_->SetProgressState(window, taskbarFlag(progress.state)))) {
            return;
        }
        if (progress.total > 0 && progress.state != TaskbarState::None &&
            progress.state != TaskbarState::Indeterminate &&
            FAILED(taskbar_->SetProgressValue(window, progress.completed, progress.total))) {
            return;
        }
        shown_ = progress;
    }

    void notify(const QString& toastXml) override {
        if (!notifier_) {
            return;
        }
        try {
            winrt::Windows::Data::Xml::Dom::XmlDocument content;
            content.LoadXml(winrt::hstring(toastXml.toStdWString()));
            Notifications::ToastNotification toast(content);
            // Runs on a thread of the notification system's.
            toast.Activated([weak = std::weak_ptr<Relay>(relay_)](
                                const Notifications::ToastNotification& /*sender*/,
                                const winrt::Windows::Foundation::IInspectable& args) {
                const auto activated = args.try_as<Notifications::ToastActivatedEventArgs>();
                const std::shared_ptr<Relay> relay = weak.lock();
                if (!activated || !relay) {
                    return;
                }
                const QString arguments = QString::fromWCharArray(
                    activated.Arguments().c_str(), static_cast<qsizetype>(activated.Arguments().size()));
                Relay* const raw = relay.get();
                // Queued to the relay: an event for a relay already deleted
                // is dropped with it.
                QMetaObject::invokeMethod(
                    raw,
                    [raw, arguments] {
                        if (raw->target != nullptr) {
                            emit raw->target->notificationActivated(arguments);
                        }
                    },
                    Qt::QueuedConnection);
            });
            notifier_.Show(toast);
            shownToasts_.push_back(std::move(toast));
            while (shownToasts_.size() > kKeptNotifications) {
                shownToasts_.pop_front();
            }
        } catch (...) {
            // Notifications turned off, or the system refused: nothing to undo.
        }
    }

private:
    [[nodiscard]] HWND handle() const {
        // WId is the native window handle on Windows.
        return reinterpret_cast<HWND>(window_->winId());
    }

    bool makeTaskbar() {
        try {
            taskbar_ = winrt::create_instance<ITaskbarList3>(CLSID_TaskbarList,
                                                             CLSCTX_INPROC_SERVER);
            if (FAILED(taskbar_->HrInit())) {
                taskbar_ = nullptr;
            }
        } catch (...) {
            taskbar_ = nullptr;
        }
        return static_cast<bool>(taskbar_);
    }

    QPointer<QWindow> window_;
    std::shared_ptr<Relay> relay_;
    winrt::com_ptr<ITaskbarList3> taskbar_;
    std::optional<TaskbarProgress> shown_;
    Notifications::ToastNotifier notifier_{nullptr};
    std::deque<Notifications::ToastNotification> shownToasts_;
};

}  // namespace

std::unique_ptr<AttentionSurface> makeAttentionSurface(QWindow& window,
                                                       AttentionIdentity identity) {
    return std::make_unique<WinAttentionSurface>(window, identity);
}

}  // namespace halo::platform
