#include "protect/KeyringProtector.h"

#include <QLoggingCategory>
#include <QMetaObject>
#include <QRandomGenerator>
#include <QSemaphore>

#include <algorithm>
#include <functional>
#include <memory>
#include <utility>

namespace halo::platform {

namespace {

Q_LOGGING_CATEGORY(lcKeyring, "halo.downloads.keyring")

using Qt::Literals::StringLiterals::operator""_s;

/// Random bytes of the name a secret is filed under.
constexpr int kNameBytes = 16;

/// What one store call answered. Shared with the store's thread, so an answer
/// arriving after the wait gave up still has somewhere to go.
template <typename T>
struct Answer {
    QSemaphore arrived;
    std::optional<core::Result<T>> result;
    bool persistent = true;
};

}  // namespace

KeyringProtector::KeyringProtector(std::unique_ptr<core::SecretStore> store,
                                   int timeoutMilliseconds)
    : store_(std::move(store)), timeoutMilliseconds_(timeoutMilliseconds) {
    anchor_.moveToThread(&thread_);
    thread_.setObjectName(u"halo-keyring"_s);
    thread_.start();
}

KeyringProtector::~KeyringProtector() {
    thread_.quit();
    thread_.wait();
}

QString KeyringProtector::keyOf(QByteArrayView sealed) {
    if (!sealed.startsWith(kPrefix)) {
        return {};
    }
    const QByteArrayView name = sealed.sliced(kPrefix.size());
    // A name this object made: hex of `kNameBytes` bytes, nothing else.
    if (name.size() != kNameBytes * 2 ||
        !std::ranges::all_of(name, [](char c) {
            return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
        })) {
        return {};
    }
    return u"vault/"_s + QString::fromLatin1(name);
}

template <typename T>
std::optional<core::Result<T>> KeyringProtector::ask(
    std::function<void(core::SecretStore&, core::Reply<T>)> start) const {
    const auto answer = std::make_shared<Answer<T>>();
    QMetaObject::invokeMethod(
        &anchor_,
        [this, start = std::move(start), answer] {
            start(*store_, [this, answer](core::Result<T> result) {
                answer->result = std::move(result);
                answer->persistent = store_->persistent();
                answer->arrived.release();
            });
        },
        Qt::QueuedConnection);

    if (!answer->arrived.tryAcquire(1, timeoutMilliseconds_)) {
        return std::nullopt;
    }
    if (!answer->persistent) {
        noteNotPersistent();
    }
    return std::move(answer->result);
}

void KeyringProtector::noteNotPersistent() const {
    if (std::exchange(warned_, true)) {
        return;
    }
    qCWarning(lcKeyring) << "No credential service: download requests are kept in memory, so an"
                            " interrupted download cannot resume after Halo restarts.";
}

std::optional<QByteArray> KeyringProtector::protect(QByteArrayView plain) const {
    QByteArray random(kNameBytes, Qt::Uninitialized);
    for (char& byte : random) {
        constexpr int kByteValues = 256;
        byte = static_cast<char>(QRandomGenerator::system()->bounded(kByteValues));
    }
    const QByteArray name = random.toHex();
    const QByteArray sealed = kPrefix.toByteArray() + name;
    const QString key = keyOf(sealed);
    const QByteArray value = plain.toByteArray();
    const auto answer = ask<std::monostate>(
        [key, value](core::SecretStore& store, core::Reply<std::monostate> reply) {
            store.write(key, value, std::move(reply));
        });
    if (!answer.has_value() || !answer->has_value()) {
        qCWarning(lcKeyring) << "a download request could not be stored"
                             << (answer.has_value() ? answer->error().message : u"(timed out)"_s);
        return std::nullopt;
    }
    return sealed;
}

std::optional<QByteArray> KeyringProtector::unprotect(QByteArrayView sealed) const {
    const QString key = keyOf(sealed);
    if (key.isEmpty()) {
        return std::nullopt;
    }
    const auto answer = ask<std::optional<QByteArray>>(
        [key](core::SecretStore& store, core::Reply<std::optional<QByteArray>> reply) {
            store.read(key, std::move(reply));
        });
    if (!answer.has_value() || !answer->has_value()) {
        return std::nullopt;
    }
    return **answer;
}

void KeyringProtector::forget(QByteArrayView sealed) const {
    const QString key = keyOf(sealed);
    if (key.isEmpty()) {
        return;
    }
    const auto answer =
        ask<std::monostate>([key](core::SecretStore& store, core::Reply<std::monostate> reply) {
            store.remove(key, std::move(reply));
        });
    if (!answer.has_value() || !answer->has_value()) {
        qCWarning(lcKeyring) << "a download request could not be removed from the keyring";
    }
}

}  // namespace halo::platform
