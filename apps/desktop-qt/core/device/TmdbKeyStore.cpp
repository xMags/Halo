#include "device/TmdbKeyStore.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QPointer>
#include <QTimer>
#include <QUrl>

#include <utility>

namespace halo::core::device {

namespace {

Q_LOGGING_CATEGORY(lcTmdbKey, "halo.tmdbkey")

using Qt::Literals::StringLiterals::operator""_s;

const QString kSecretKey = u"device-tmdb-key"_s;
constexpr int kCheckTimeoutMilliseconds = 10'000;
constexpr int kVersion = 1;

}  // namespace

TmdbKeyStore::TmdbKeyStore(std::shared_ptr<SecretStore> secrets,
                           std::shared_ptr<HttpTransport> transport, QObject* parent)
    : QObject(parent), secrets_(std::move(secrets)), transport_(std::move(transport)) {}

void TmdbKeyStore::load() {
    const quint64 before = changes_;
    QPointer<TmdbKeyStore> self(this);
    secrets_->read(kSecretKey, [self, before](Result<std::optional<QByteArray>> saved) {
        if (self == nullptr || self->changes_ != before) {
            return;
        }
        self->credential_.reset();
        self->refused_ = false;
        if (!saved) {
            qCWarning(lcTmdbKey) << "the TMDB key could not be read:" << describe(saved.error());
        } else if (saved->has_value()) {
            const QJsonObject stored = QJsonDocument::fromJson(**saved).object();
            const QJsonObject credential = stored.value(u"credential"_s).toObject();
            // Read back through the same shape check it was saved with.
            const std::optional<people::TmdbCredential> parsed =
                people::parseTmdbCredential(credential.value(u"value"_s).toString());
            const QString kind = credential.value(u"kind"_s).toString();
            const bool kindMatches =
                parsed.has_value() &&
                (parsed->kind == people::TmdbCredential::Kind::ApiKey ? kind == u"apiKey"_s
                                                                      : kind == u"readToken"_s);
            if (stored.value(u"version"_s).toInt() == kVersion && kindMatches &&
                stored.value(u"refused"_s).isBool()) {
                self->credential_ = parsed;
                self->refused_ = stored.value(u"refused"_s).toBool();
            }
        }
        self->status_ = !self->credential_ ? Status::None
                        : self->refused_   ? Status::Refused
                                           : Status::Working;
        emit self->changed();
    });
}

std::optional<people::TmdbCredential> TmdbKeyStore::usable() const {
    return refused_ ? std::nullopt : credential_;
}

void TmdbKeyStore::save(const QString& pasted, std::function<void(SaveResult)> done) {
    const std::optional<people::TmdbCredential> parsed = people::parseTmdbCredential(pasted);
    if (!parsed.has_value()) {
        QTimer::singleShot(0, [done = std::move(done)] { done(SaveResult::NotAKey); });
        return;
    }
    // Asked before it is kept, so a key TMDB refuses never turns the
    // features on. The answer's body is not needed.
    HttpRequest request;
    request.method = QByteArrayLiteral("GET");
    request.headersOnly = true;
    request.timeoutMilliseconds = kCheckTimeoutMilliseconds;
    request.headers.append({QByteArrayLiteral("Accept"), QByteArrayLiteral("application/json")});
    QByteArray url = QByteArrayLiteral("https://api.themoviedb.org/3/configuration");
    if (parsed->kind == people::TmdbCredential::Kind::ReadToken) {
        request.headers.append({QByteArrayLiteral("Authorization"), "Bearer " + parsed->value.toUtf8()});
    } else {
        url += "?api_key=" + QUrl::toPercentEncoding(parsed->value);
    }
    request.url = QUrl::fromEncoded(url);
    QPointer<TmdbKeyStore> self(this);
    static_cast<void>(transport_->send(
        std::move(request), [self, credential = *parsed, done = std::move(done)](Result<HttpResponse> answer) {
            if (self == nullptr) {
                return;
            }
            if (!answer) {
                done(SaveResult::Unreachable);
                return;
            }
            if (answer->status == 401) {
                done(SaveResult::Refused);
                return;
            }
            if (answer->status < 200 || answer->status >= 300) {
                done(SaveResult::Unreachable);
                return;
            }
            const std::optional<people::TmdbCredential> previous = self->credential_;
            const bool previousRefused = self->refused_;
            ++self->changes_;
            self->credential_ = credential;
            self->refused_ = false;
            self->persist([self, previous, previousRefused, done](Result<std::monostate> kept) {
                if (self == nullptr) {
                    return;
                }
                if (!kept) {
                    // Nothing changed after all.
                    self->credential_ = previous;
                    self->refused_ = previousRefused;
                    done(SaveResult::NotStored);
                    return;
                }
                self->status_ = Status::Working;
                emit self->changed();
                done(SaveResult::Saved);
            });
        }));
}

void TmdbKeyStore::remove(Reply<std::monostate> reply) {
    ++changes_;
    credential_.reset();
    refused_ = false;
    status_ = Status::None;
    emit changed();
    persist(std::move(reply));
}

void TmdbKeyStore::markRefused(const people::TmdbCredential& credential) {
    // Only the key it was about: one replaced since keeps its own standing.
    if (!credential_.has_value() || credential_->value != credential.value || refused_) {
        return;
    }
    ++changes_;
    refused_ = true;
    status_ = Status::Refused;
    emit changed();
    persist(nullptr);
}

void TmdbKeyStore::persist(Reply<std::monostate> reply) {
    const auto done = [reply = std::move(reply)](Result<std::monostate> written) {
        if (!written) {
            qCWarning(lcTmdbKey) << "the TMDB key could not be saved:" << describe(written.error());
        }
        if (reply) {
            reply(std::move(written));
        }
    };
    if (!credential_.has_value()) {
        secrets_->remove(kSecretKey, done);
        return;
    }
    const QJsonObject stored{
        {u"version"_s, kVersion},
        {u"credential"_s,
         QJsonObject{{u"kind"_s, credential_->kind == people::TmdbCredential::Kind::ApiKey
                                     ? u"apiKey"_s
                                     : u"readToken"_s},
                     {u"value"_s, credential_->value}}},
        {u"refused"_s, refused_},
    };
    secrets_->write(kSecretKey, QJsonDocument(stored).toJson(QJsonDocument::Compact), done);
}

}  // namespace halo::core::device
