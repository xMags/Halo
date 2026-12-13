#include "error/Error.h"

namespace halo::core {

QStringView errorKindName(ErrorKind kind) noexcept {
    switch (kind) {
    case ErrorKind::Network:
        return u"network";
    case ErrorKind::Unauthorized:
        return u"unauthorized";
    case ErrorKind::ServerStatus:
        return u"serverStatus";
    case ErrorKind::InvalidResponse:
        return u"invalidResponse";
    case ErrorKind::Cancelled:
        return u"cancelled";
    case ErrorKind::Storage:
        return u"storage";
    case ErrorKind::Unsupported:
        return u"unsupported";
    }
    return u"unknown";
}

QString describe(const Error& error) {
    return QStringLiteral("%1: %2").arg(errorKindName(error.kind), error.message);
}

}  // namespace halo::core
