#include "process/ProcessHardening.h"

#include <QString>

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

void note(const QString& message) {
    const std::scoped_lock lock(recorderLock());
    if (recorder()) {
        recorder()(message);
    }
}

[[noreturn]] void onTerminate() {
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

LONG WINAPI onUnhandledException(EXCEPTION_POINTERS* info) {
    const EXCEPTION_RECORD* const record = info != nullptr ? info->ExceptionRecord : nullptr;
    if (record != nullptr) {
        note(u"unhandled exception 0x%1 at %2"_s
                 .arg(static_cast<quint32>(record->ExceptionCode), 8, 16, QLatin1Char('0'))
                 .arg(reinterpret_cast<quintptr>(record->ExceptionAddress), 0, 16));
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
