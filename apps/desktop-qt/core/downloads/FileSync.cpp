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

}  // namespace halo::core::downloads
