#pragma once

#include "downloads/DownloadTypes.h"

#include <QByteArray>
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

/// The validator an answer names: a strong ETag, else Last-Modified, else
/// nothing. Only these can stand behind a later resume.
[[nodiscard]] QString validatorOf(const QByteArray& etag, const QByteArray& lastModified);

/// What a ranged answer must match to continue a download.
struct ExpectedRange {
    /// The first byte asked for.
    quint64 start = 0;
    /// The size the download was saved at; 0 when none is known yet.
    quint64 total = 0;
    /// The validator the download was saved under; empty when none applies.
    QString validator;
};

/// Whether a 206 continues the object asked for, exactly where it was asked
/// to: its range starts at `start`, it carries as many bytes as the range
/// says (when it states a `Content-Length`), it is the size the download was
/// saved at (when one is known) and it names no other validator than the
/// saved one (when both exist). A source that ignored `If-Range` and now
/// serves another object fails here rather than being spliced onto the part.
[[nodiscard]] bool continuesObject(const std::optional<ContentRange>& range,
                                   const QByteArray& contentLength, const QString& freshValidator,
                                   const ExpectedRange& expected);

enum class Verdict { Ok, Permanent, Retryable };

struct Classified {
    Verdict verdict = Verdict::Ok;
    Failure failure = Failure::Unknown;
};

/// Whether a request header belongs to the transfer itself (its range, its
/// encoding, the connection) and so is never taken from an add-on: one that
/// set its own `Range` or `Accept-Encoding` would make the bytes that arrive
/// differ from the bytes asked for.
[[nodiscard]] bool ownedByTransfer(QByteArrayView name);

/// What a status means for a transfer: 401 and 403 mean the link expired and
/// a retry of it can never succeed; 404 and other refusals leave a retry to
/// the person.
[[nodiscard]] Classified classify(int status);

}  // namespace halo::core::downloads
