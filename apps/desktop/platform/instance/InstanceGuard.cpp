#include "instance/InstanceGuard.h"

#include <QDir>
#include <QStandardPaths>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace halo::platform {

namespace {
using Qt::Literals::StringLiterals::operator""_s;
}  // namespace

InstanceGuard::InstanceGuard(QString name) : name_(std::move(name)) {}

#ifdef Q_OS_WIN

InstanceGuard::~InstanceGuard() {
    if (mutex_ != nullptr) {
        // Only the thread that owns it can release; otherwise closing the
        // handle is all there is to do and Windows abandons it with the thread.
        static_cast<void>(ReleaseMutex(static_cast<HANDLE>(mutex_)));
        static_cast<void>(CloseHandle(static_cast<HANDLE>(mutex_)));
    }
}

InstanceGuard::Claim InstanceGuard::claim(std::chrono::milliseconds wait) {
    const QString mutexName = u"Local\\"_s + name_;
    HANDLE const handle = CreateMutexW(nullptr, TRUE, reinterpret_cast<LPCWSTR>(mutexName.utf16()));
    if (handle == nullptr) {
        return GetLastError() == ERROR_ACCESS_DENIED ? Claim::HeldElsewhere : Claim::Unknown;
    }
    if (GetLastError() != ERROR_ALREADY_EXISTS) {
        // Held for the life of the process on purpose: Windows releases it
        // when the process ends, however it ends.
        mutex_ = handle;
        return Claim::Owned;
    }
    if (wait.count() > 0) {
        const DWORD waited = WaitForSingleObject(handle, static_cast<DWORD>(wait.count()));
        if (waited == WAIT_OBJECT_0 || waited == WAIT_ABANDONED) {
            mutex_ = handle;
            return Claim::Owned;
        }
    }
    static_cast<void>(CloseHandle(handle));
    return Claim::HeldElsewhere;
}

#else

InstanceGuard::~InstanceGuard() = default;

InstanceGuard::Claim InstanceGuard::claim(std::chrono::milliseconds wait) {
    const QString path = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation))
                             .filePath(name_ + u".lock"_s);
    auto lock = std::make_unique<QLockFile>(path);
    // A holder that crashed leaves a lock that goes stale on its own: the
    // lock file names the holder, and one that is gone no longer counts.
    if (lock->tryLock(static_cast<int>(wait.count()))) {
        lock_ = std::move(lock);
        return Claim::Owned;
    }
    return lock->error() == QLockFile::LockFailedError ? Claim::HeldElsewhere : Claim::Unknown;
}

#endif

}  // namespace halo::platform
