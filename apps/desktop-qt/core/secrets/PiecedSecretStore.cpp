#include "secrets/PiecedSecretStore.h"

#include <QCryptographicHash>
#include <QList>

#include <algorithm>
#include <optional>
#include <utility>

namespace halo::core {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

/// How a header starts. No session starts so (they are JSON), and a value
/// that does is split like a large one, so it is never read as a header.
const QByteArray kMarker = QByteArrayLiteral("\x01halo-pieces\n");

/// What a split value's own entry says: `<marker><count>\n<sha256 hex>`.
struct Header {
    int count = 0;
    QByteArray digest;

    /// Names this value's pieces apart from another value's.
    [[nodiscard]] QString tag() const { return QString::fromLatin1(digest.left(16)); }
};

QByteArray digestOf(const QByteArray& value) {
    return QCryptographicHash::hash(value, QCryptographicHash::Sha256).toHex();
}

QByteArray encodeHeader(const Header& header) {
    return kMarker + QByteArray::number(header.count) + '\n' + header.digest;
}

/// The header in `entry`; nothing when it is not one, or not a sound one.
std::optional<Header> decodeHeader(const QByteArray& entry) {
    if (!entry.startsWith(kMarker)) {
        return std::nullopt;
    }
    const QList<QByteArray> parts = entry.mid(kMarker.size()).split('\n');
    if (parts.size() != 2 || parts.at(1).size() != 64) {
        return std::nullopt;
    }
    bool number = false;
    const int count = parts.at(0).toInt(&number);
    if (!number || count < 1 || count > PiecedSecretStore::kMaximumPieces) {
        return std::nullopt;
    }
    return Header{count, parts.at(1)};
}

QString pieceKey(const QString& key, const Header& header, int index) {
    return key + u'#' + header.tag() + u'.' + QString::number(index);
}

Error broken(const QString& why) {
    return Error{ErrorKind::Storage, why};
}

/// Reads the pieces from `index` on, and answers with the whole value once
/// it matches the header's hash.
void readPieces(std::shared_ptr<SecretStore> inner, QString key, Header header, int index,
                QByteArray gathered, Reply<std::optional<QByteArray>> reply) {
    if (index == header.count) {
        if (digestOf(gathered) != header.digest) {
            reply(std::unexpected(broken(u"the stored pieces do not match their header"_s)));
            return;
        }
        reply(std::optional<QByteArray>(std::move(gathered)));
        return;
    }
    const QString name = pieceKey(key, header, index);
    SecretStore& store = *inner;
    store.read(name, [inner = std::move(inner), key = std::move(key), header, index,
                      gathered = std::move(gathered),
                      reply = std::move(reply)](Result<std::optional<QByteArray>> piece) mutable {
        if (!piece) {
            reply(std::unexpected(piece.error()));
            return;
        }
        if (!piece->has_value()) {
            reply(std::unexpected(broken(u"a stored piece is missing"_s)));
            return;
        }
        gathered += **piece;
        readPieces(std::move(inner), std::move(key), header, index + 1, std::move(gathered),
                   std::move(reply));
    });
}

/// Writes `pieces` from `index` on, stopping at the first failure.
void writePieces(std::shared_ptr<SecretStore> inner, QString key, Header header,
                 QList<QByteArray> pieces, int index, Reply<std::monostate> reply) {
    if (index == pieces.size()) {
        reply(std::monostate{});
        return;
    }
    const QString name = pieceKey(key, header, index);
    const QByteArray piece = pieces.at(index);
    SecretStore& store = *inner;
    store.write(name, piece,
                [inner = std::move(inner), key = std::move(key), header, pieces = std::move(pieces),
                 index, reply = std::move(reply)](Result<std::monostate> written) mutable {
                    if (!written) {
                        reply(std::move(written));
                        return;
                    }
                    writePieces(std::move(inner), std::move(key), header, std::move(pieces),
                                index + 1, std::move(reply));
                });
}

/// Removes every piece `header` names, going on past a failure, and answers
/// with the first failure if there was one.
void removePieces(std::shared_ptr<SecretStore> inner, QString key, Header header, int index,
                  Result<std::monostate> outcome, Reply<std::monostate> reply) {
    if (index == header.count) {
        reply(std::move(outcome));
        return;
    }
    const QString name = pieceKey(key, header, index);
    SecretStore& store = *inner;
    store.remove(name, [inner = std::move(inner), key = std::move(key), header, index,
                        outcome = std::move(outcome),
                        reply = std::move(reply)](Result<std::monostate> removed) mutable {
        if (outcome && !removed) {
            outcome = std::move(removed);
        }
        removePieces(std::move(inner), std::move(key), header, index + 1, std::move(outcome),
                     std::move(reply));
    });
}

}  // namespace

PiecedSecretStore::PiecedSecretStore(std::shared_ptr<SecretStore> inner, qsizetype pieceBytes)
    : inner_(std::move(inner)), pieceBytes_(std::max<qsizetype>(1, pieceBytes)) {}

void PiecedSecretStore::read(const QString& key, Reply<std::optional<QByteArray>> reply) {
    inner_->read(key, [inner = inner_, key,
                       reply = std::move(reply)](Result<std::optional<QByteArray>> entry) mutable {
        if (!entry || !entry->has_value()) {
            reply(std::move(entry));
            return;
        }
        const std::optional<Header> header = decodeHeader(**entry);
        if (!header.has_value()) {
            if ((*entry)->startsWith(kMarker)) {
                reply(std::unexpected(broken(u"the stored header cannot be read"_s)));
                return;
            }
            reply(std::move(entry));
            return;
        }
        readPieces(std::move(inner), std::move(key), *header, 0, {}, std::move(reply));
    });
}

void PiecedSecretStore::write(const QString& key, const QByteArray& value,
                              Reply<std::monostate> reply) {
    // What is there now: its pieces are removed once the new value is down.
    inner_->read(key, [inner = inner_, key, value, pieceBytes = pieceBytes_,
                       reply = std::move(reply)](Result<std::optional<QByteArray>> current) mutable {
        std::optional<Header> before;
        if (current && current->has_value()) {
            before = decodeHeader(**current);
        }
        // Answers once the pieces `before` named are gone, unless the new
        // value is the same one. The value is saved either way: a piece that
        // could not be removed is left over, not lost.
        const auto finish = [inner, key, before](std::optional<QString> keptTag,
                                                 Reply<std::monostate> done) {
            if (!before.has_value() || keptTag == before->tag()) {
                done(std::monostate{});
                return;
            }
            removePieces(inner, key, *before, 0, std::monostate{},
                         [done = std::move(done)](Result<std::monostate>) {
                             done(std::monostate{});
                         });
        };
        if (value.size() <= pieceBytes && !value.startsWith(kMarker)) {
            SecretStore& store = *inner;
            store.write(key, value,
                        [finish, reply = std::move(reply)](Result<std::monostate> written) mutable {
                            if (!written) {
                                reply(std::move(written));
                                return;
                            }
                            finish(std::nullopt, std::move(reply));
                        });
            return;
        }
        QList<QByteArray> pieces;
        for (qsizetype at = 0; at < value.size(); at += pieceBytes) {
            pieces.append(value.mid(at, pieceBytes));
        }
        if (pieces.size() > kMaximumPieces) {
            reply(std::unexpected(broken(u"the value is too large to store"_s)));
            return;
        }
        const Header header{static_cast<int>(pieces.size()), digestOf(value)};
        writePieces(inner, key, header, std::move(pieces), 0,
                    [inner, key, header, finish,
                     reply = std::move(reply)](Result<std::monostate> written) mutable {
                        if (!written) {
                            reply(std::move(written));
                            return;
                        }
                        // The header last: until it is down, the value before
                        // is the one that reads back.
                        SecretStore& store = *inner;
                        store.write(key, encodeHeader(header),
                                    [header, finish, reply = std::move(reply)](
                                        Result<std::monostate> headed) mutable {
                                        if (!headed) {
                                            reply(std::move(headed));
                                            return;
                                        }
                                        finish(header.tag(), std::move(reply));
                                    });
                    });
    });
}

void PiecedSecretStore::remove(const QString& key, Reply<std::monostate> reply) {
    inner_->read(key, [inner = inner_, key,
                       reply = std::move(reply)](Result<std::optional<QByteArray>> current) mutable {
        std::optional<Header> pieces;
        if (current && current->has_value()) {
            pieces = decodeHeader(**current);
        }
        // The header first: once it is gone the value is, whatever happens
        // to its pieces after.
        SecretStore& store = *inner;
        store.remove(key, [inner, key, pieces,
                           reply = std::move(reply)](Result<std::monostate> removed) mutable {
            if (!removed || !pieces.has_value()) {
                reply(std::move(removed));
                return;
            }
            removePieces(std::move(inner), std::move(key), *pieces, 0, std::monostate{},
                         std::move(reply));
        });
    });
}

}  // namespace halo::core
