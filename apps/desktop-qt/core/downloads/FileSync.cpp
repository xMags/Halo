#include "downloads/FileSync.h"

#include <QFile>

#ifdef Q_OS_WIN
#include <windows.h>

#include <io.h>
#else
#include <unistd.h>
#endif

namespace halo::core::downloads {

bool syncFile(QFile& file) {
    if (!file.isOpen() || !file.flush()) {
        return false;
    }
    const int descriptor = file.handle();
    if (descriptor < 0) {
        return false;
    }
#ifdef Q_OS_WIN
    const intptr_t handle = _get_osfhandle(descriptor);
    return handle != -1 && FlushFileBuffers(reinterpret_cast<HANDLE>(handle)) != 0;
#else
    return fsync(descriptor) == 0;
#endif
}

void markSparse(QFile& file) {
#ifdef Q_OS_WIN
    const int descriptor = file.isOpen() ? file.handle() : -1;
    if (descriptor < 0) {
        return;
    }
    const intptr_t handle = _get_osfhandle(descriptor);
    if (handle == -1) {
        return;
    }
    DWORD returned = 0;
    static_cast<void>(DeviceIoControl(reinterpret_cast<HANDLE>(handle), FSCTL_SET_SPARSE, nullptr,
                                      0, nullptr, 0, &returned, nullptr));
#else
    // Extending a file leaves a hole on the volumes Linux uses.
    static_cast<void>(file);
#endif
}

bool isPreallocated(QFile& file) {
#ifdef Q_OS_WIN
    const int descriptor = file.isOpen() ? file.handle() : -1;
    if (descriptor < 0) {
        return false;
    }
    const intptr_t handle = _get_osfhandle(descriptor);
    BY_HANDLE_FILE_INFORMATION information{};
    return handle != -1 &&
           GetFileInformationByHandle(reinterpret_cast<HANDLE>(handle), &information) != 0 &&
           (information.dwFileAttributes & FILE_ATTRIBUTE_SPARSE_FILE) == 0;
#else
    static_cast<void>(file);
    return false;
#endif
}

}  // namespace halo::core::downloads
