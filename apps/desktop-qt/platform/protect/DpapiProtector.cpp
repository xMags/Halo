#include "protect/DpapiProtector.h"

// clang-format off
#include <windows.h>
#include <wincrypt.h>
// clang-format on

namespace halo::platform {

namespace {

// The entropy ties a sealed request to this use, so another program's DPAPI
// blob for the same user is not accepted as one.
constexpr char kEntropy[] = "halo-preview/download-request/v1";

DATA_BLOB blobOf(QByteArrayView bytes) {
    return {static_cast<DWORD>(bytes.size()),
            reinterpret_cast<BYTE*>(const_cast<char*>(bytes.data()))};  // NOLINT
}

std::optional<QByteArray> take(DATA_BLOB& out) {
    QByteArray result(reinterpret_cast<const char*>(out.pbData),
                      static_cast<qsizetype>(out.cbData));  // NOLINT
    LocalFree(out.pbData);
    return result;
}

}  // namespace

std::optional<QByteArray> DpapiProtector::protect(QByteArrayView plain) const {
    DATA_BLOB in = blobOf(plain);
    DATA_BLOB entropy = blobOf(QByteArrayView(kEntropy, sizeof(kEntropy) - 1));
    DATA_BLOB out{};
    if (!CryptProtectData(&in, L"Halo", &entropy, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN,
                          &out)) {
        return std::nullopt;
    }
    return take(out);
}

std::optional<QByteArray> DpapiProtector::unprotect(QByteArrayView sealed) const {
    DATA_BLOB in = blobOf(sealed);
    DATA_BLOB entropy = blobOf(QByteArrayView(kEntropy, sizeof(kEntropy) - 1));
    DATA_BLOB out{};
    if (!CryptUnprotectData(&in, nullptr, &entropy, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN,
                            &out)) {
        return std::nullopt;
    }
    return take(out);
}

}  // namespace halo::platform
