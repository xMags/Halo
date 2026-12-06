#include "process/ProcessHardening.h"

#include <QDir>
#include <QString>

#include <array>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <mutex>
#include <utility>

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

/// Where the exception filter appends its line, opened at install. The
/// filter may run on a corrupt or locked heap, so it allocates nothing and
/// opens nothing (opening a file by its path allocates inside Windows): the
/// line is built in `line()` and written to this handle with one `WriteFile`.
HANDLE& crashFileHandle() {
    static HANDLE file = INVALID_HANDLE_VALUE;
    return file;
}

/// The line being written. One at a time: `startRecording` admits one.
std::array<char, 8192>& line() {
    static std::array<char, 8192> text{};
    return text;
}

/// Appends to a fixed buffer, cutting what does not fit. No allocation.
class LineWriter {
public:
    explicit LineWriter(std::array<char, 8192>& buffer) : buffer_(buffer) {}

    void text(const char* value) {
        for (; *value != '\0'; ++value) {
            put(*value);
        }
    }

    void hex(std::uint64_t value, int minimumDigits = 1) {
        std::array<char, 16> digits{};
        int count = 0;
        do {
            digits.at(static_cast<std::size_t>(count++)) = "0123456789abcdef"[value & 0xF];
            value >>= 4;
        } while (value != 0 && count < 16);
        for (int pad = count; pad < minimumDigits; ++pad) {
            put('0');
        }
        while (count > 0) {
            put(digits.at(static_cast<std::size_t>(--count)));
        }
    }

    void decimal(unsigned value, int width) {
        std::array<char, 10> digits{};
        int count = 0;
        do {
            digits.at(static_cast<std::size_t>(count++)) = static_cast<char>('0' + value % 10);
            value /= 10;
        } while (value != 0 && count < 10);
        for (int pad = count; pad < width; ++pad) {
            put('0');
        }
        while (count > 0) {
            put(digits.at(static_cast<std::size_t>(--count)));
        }
    }

    /// `wide` as UTF-8, converted straight into the buffer.
    void wide(const wchar_t* value, int length) {
        const int room = static_cast<int>(buffer_.size()) - 1 - static_cast<int>(size_);
        if (room <= 0 || length <= 0) {
            return;
        }
        const int written = WideCharToMultiByte(CP_UTF8, 0, value, length, buffer_.data() + size_,
                                                room, nullptr, nullptr);
        size_ += static_cast<std::size_t>(written > 0 ? written : 0);
    }

    [[nodiscard]] const char* data() const { return buffer_.data(); }
    [[nodiscard]] std::size_t size() const { return size_; }

private:
    void put(char character) {
        // One byte stays free for the line's end.
        if (size_ + 1 < buffer_.size()) {
            buffer_.at(size_++) = character;
        }
    }

    std::array<char, 8192>& buffer_;
    std::size_t size_ = 0;
};

/// `Qt6Quick.dll+0x1a2b3c` for an address, so a crash line can be resolved
/// against that module's symbols; the bare address when no module holds it.
void writePlace(LineWriter& out, const void* address) {
    HMODULE module = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                               GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           static_cast<LPCWSTR>(address), &module) == FALSE ||
        module == nullptr) {
        out.text("0x");
        out.hex(reinterpret_cast<std::uintptr_t>(address));
        return;
    }
    std::array<wchar_t, MAX_PATH> path{};
    const DWORD length = GetModuleFileNameW(module, path.data(), static_cast<DWORD>(path.size()));
    DWORD name = length;
    while (name > 0 && path.at(name - 1) != L'\\') {
        --name;
    }
    out.wide(path.data() + name, static_cast<int>(length - name));
    out.text("+0x");
    out.hex(reinterpret_cast<std::uintptr_t>(address) - reinterpret_cast<std::uintptr_t>(module));
}

/// Appends the line, as `CrashLog::record` writes one: a UTC time, a space,
/// the message, and a line end, in one write.
void appendLine(const LineWriter& out) {
    const HANDLE file = crashFileHandle();
    if (file == INVALID_HANDLE_VALUE) {
        return;
    }
    DWORD written = 0;
    static_cast<void>(
        WriteFile(file, out.data(), static_cast<DWORD>(out.size()), &written, nullptr));
}

LONG WINAPI onUnhandledException(EXCEPTION_POINTERS* info) {
    // Before anything else: a fault in here comes back to this filter.
    if (!startRecording()) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    LineWriter out(line());
    SYSTEMTIME now{};
    GetSystemTime(&now);
    out.decimal(now.wYear, 4);
    out.text("-");
    out.decimal(now.wMonth, 2);
    out.text("-");
    out.decimal(now.wDay, 2);
    out.text("T");
    out.decimal(now.wHour, 2);
    out.text(":");
    out.decimal(now.wMinute, 2);
    out.text(":");
    out.decimal(now.wSecond, 2);
    out.text("Z unhandled exception");
    const EXCEPTION_RECORD* const record = info != nullptr ? info->ExceptionRecord : nullptr;
    if (record != nullptr) {
        out.text(" 0x");
        out.hex(static_cast<std::uint32_t>(record->ExceptionCode), 8);
        out.text(" at ");
        writePlace(out, record->ExceptionAddress);
        // The frames above the handler: the system's dispatcher first, then
        // the code that faulted and its callers.
        constexpr ULONG kFrames = 24;
        std::array<void*, kFrames> frames{};
        const USHORT captured = RtlCaptureStackBackTrace(0, kFrames, frames.data(), nullptr);
        out.text("; stack ");
        for (USHORT i = 0; i < captured; ++i) {
            if (i > 0) {
                out.text(" < ");
            }
            writePlace(out, frames.at(i));
        }
    }
    out.text("\n");
    appendLine(out);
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

void installCrashRecorder(std::function<void(const QString&)> record, const QString& crashFile) {
    {
        const std::scoped_lock lock(recorderLock());
        recorder() = std::move(record);
    }
    std::set_terminate(onTerminate);
#ifdef Q_OS_WIN
    // Open for the whole run, appending only. Others may read, write and
    // empty it: `CrashLog` copies a full log aside and empties it in place,
    // so a line from the filter still lands at the end of this file.
    const QString native = QDir::toNativeSeparators(crashFile);
    const HANDLE file = CreateFileW(reinterpret_cast<LPCWSTR>(native.utf16()), FILE_APPEND_DATA,
                                    FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                    nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    const HANDLE before = std::exchange(crashFileHandle(), file);
    if (before != INVALID_HANDLE_VALUE) {
        CloseHandle(before);
    }
    SetUnhandledExceptionFilter(onUnhandledException);
#else
    static_cast<void>(crashFile);
#endif
}

}  // namespace halo::platform
