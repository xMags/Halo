#include "process/ProcessHardening.h"

#include <QString>
#include <QStringList>

#include <array>
#include <atomic>
#include <cstdlib>
#include <exception>
#include <mutex>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace halo::platform {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

std::mutex& recorderLock() {
    static std::mutex lock;
    return lock;
}

std::function<void(const QString&)>& recorder() {
    static std::function<void(const QString&)> record;
    return record;
}

/// Set while a crash is being written. A fault in the middle of writing it
/// (which comes back through the same handler, on the same thread) or a
/// second crash on another thread must not wait for the first: the dying
/// process would hang instead of ending. Only the first is written.
std::atomic_flag& recording() {
    static std::atomic_flag flag;
    return flag;
}

/// Claims the right to write the crash; false when one is already being written.
bool startRecording() {
    return !recording().test_and_set();
}

void note(const QString& message) {
    const std::unique_lock lock(recorderLock(), std::try_to_lock);
    if (lock.owns_lock() && recorder()) {
        recorder()(message);
    }
}

[[noreturn]] void onTerminate() {
    if (!startRecording()) {
        std::abort();
    }
    QString what = u"std::terminate called"_s;
    if (const std::exception_ptr active = std::current_exception()) {
        try {
            std::rethrow_exception(active);
        } catch (const std::exception& error) {
            what += u": "_s + QString::fromUtf8(error.what());
        } catch (...) {
            what += u" with an exception that is not a std::exception"_s;
        }
    }
    note(what);
    std::abort();
}

#ifdef Q_OS_WIN

/// `Qt6Quick.dll+0x1a2b3c` for an address, so a crash line can be resolved
/// against that module's symbols; the bare address when no module holds it.
QString placeOf(const void* address) {
    HMODULE module = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                               GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           static_cast<LPCWSTR>(address), &module) == FALSE ||
        module == nullptr) {
        return u"0x%1"_s.arg(reinterpret_cast<quintptr>(address), 0, 16);
    }
    std::array<wchar_t, MAX_PATH> path{};
    const DWORD length = GetModuleFileNameW(module, path.data(), static_cast<DWORD>(path.size()));
    const QString file = QString::fromWCharArray(path.data(), static_cast<qsizetype>(length));
    const qsizetype slash = file.lastIndexOf(u'\\');
    return u"%1+0x%2"_s.arg(file.mid(slash + 1))
        .arg(reinterpret_cast<quintptr>(address) - reinterpret_cast<quintptr>(module), 0, 16);
}

LONG WINAPI onUnhandledException(EXCEPTION_POINTERS* info) {
    // Before anything is allocated: a fault in here comes back to this filter.
    if (!startRecording()) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    const EXCEPTION_RECORD* const record = info != nullptr ? info->ExceptionRecord : nullptr;
    if (record != nullptr) {
        // The frames above the handler: the system's dispatcher first, then
        // the code that faulted and its callers.
        constexpr ULONG kFrames = 24;
        std::array<void*, kFrames> frames{};
        const USHORT captured = RtlCaptureStackBackTrace(0, kFrames, frames.data(), nullptr);
        QStringList stack;
        for (USHORT i = 0; i < captured; ++i) {
            stack.append(placeOf(frames.at(i)));
        }
        note(u"unhandled exception 0x%1 at %2; stack %3"_s
                 .arg(static_cast<quint32>(record->ExceptionCode), 8, 16, QLatin1Char('0'))
                 .arg(placeOf(record->ExceptionAddress), stack.join(u" < "_s)));
    } else {
        note(u"unhandled exception"_s);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

#endif

}  // namespace

std::optional<QString> refuseExtensionPoints() {
#ifdef Q_OS_WIN
    PROCESS_MITIGATION_EXTENSION_POINT_DISABLE_POLICY policy{};
    policy.DisableExtensionPoints = 1;
    if (SetProcessMitigationPolicy(ProcessExtensionPointDisablePolicy, &policy, sizeof(policy))) {
        return std::nullopt;
    }
    return u"could not refuse extension-point DLLs (error %1)"_s.arg(GetLastError());
#else
    return std::nullopt;
#endif
}

void installCrashRecorder(std::function<void(const QString&)> record) {
    {
        const std::scoped_lock lock(recorderLock());
        recorder() = std::move(record);
    }
    std::set_terminate(onTerminate);
#ifdef Q_OS_WIN
    SetUnhandledExceptionFilter(onUnhandledException);
#endif
}

}  // namespace halo::platform
