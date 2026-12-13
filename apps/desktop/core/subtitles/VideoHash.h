#pragma once

#include "async/Reply.h"
#include "net/HttpTransport.h"

#include <QByteArrayView>
#include <QList>
#include <QPair>
#include <QString>

#include <optional>

namespace halo::core {

/// The OpenSubtitles hash: the file size plus the sum of the first and last
/// 64 KiB read as little-endian 64-bit words, all modulo 2^64, as 16
/// lower-case hex digits. Matching by hash instead of title guesswork is what
/// makes subtitle results accurate; add-ons accept it as the `videoHash`
/// extra. The same rule as `packages/core/src/subtitles/hash.ts`, held to
/// `packages/core/test/vectors/video-hash.json`.
struct VideoHash {
    QString hash;
    qint64 size = 0;

    friend bool operator==(const VideoHash&, const VideoHash&) = default;
};

/// The length of the chunk the hash is defined over.
inline constexpr qint64 kVideoHashChunkBytes = 65536;

/// The hash from chunks the caller has read itself, such as the ends of a
/// downloaded file. A chunk whose length is not a multiple of 8 counts its
/// last bytes as one word padded with zeros at the high end.
[[nodiscard]] VideoHash computeVideoHashFromChunks(qint64 size, QByteArrayView head,
                                                   QByteArrayView tail);

/// The hash of a file on this machine, from its two ends; none when it
/// cannot be read or is smaller than two chunks, as for a link. Reads 128
/// KB from disk: call it away from the GUI thread.
[[nodiscard]] std::optional<VideoHash> computeVideoHashOfFile(const QString& path);

/// The hash of the file a link leads to, read with HTTP range requests so
/// nothing near the whole file is downloaded. Best effort: a caller falls
/// back to a name-based search when the host rejects ranges (the reply is
/// then an `InvalidResponse` or `ServerStatus` error), or when the file is
/// smaller than two chunks.
///
/// One byte is asked for with a ranged GET first, never a HEAD: a debrid
/// add-on's play link may answer HEAD differently from GET (ElfHosted sends
/// HEAD on a good link to its placeholder clip), and the hash must describe
/// the file the player will get. The size comes from `Content-Range`, and the
/// chunks are read from where the redirects ended, so both come from that one
/// file and the play link is resolved once rather than once per request.
///
/// `headers` are the request headers the stream needs (a Referer, an auth
/// header), sent with every one of these requests as the player sends them.
[[nodiscard]] Call computeVideoHash(HttpTransport& transport, const QString& url,
                                    Reply<VideoHash> reply,
                                    QList<QPair<QByteArray, QByteArray>> headers = {});

}  // namespace halo::core
