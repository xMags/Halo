#pragma once

#include "downloads/DownloadTypes.h"

#include <QString>
#include <QtGlobal>

#include <optional>

namespace halo::core::downloads {

/// What a source's `Content-Range` says about the whole file.
struct ContentRange {
    quint64 start = 0;
    quint64 end = 0;
    quint64 total = 0;
};

/// `bytes <start>-<end>/<total>`, and nothing for a header that is not one or
/// contradicts itself.
[[nodiscard]] std::optional<ContentRange> parseContentRange(const QString& value);

enum class Verdict { Ok, Permanent, Retryable };

struct Classified {
    Verdict verdict = Verdict::Ok;
    Failure failure = Failure::Unknown;
};

/// What a status means for a transfer: a link that stopped resolving answers
/// 404 as often as 403, and a retry of it can never succeed.
[[nodiscard]] Classified classify(int status);

}  // namespace halo::core::downloads
