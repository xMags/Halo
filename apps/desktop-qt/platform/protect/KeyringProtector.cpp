#include "protect/KeyringProtector.h"

#include <QEventLoop>
#include <QLoggingCategory>
#include <QPointer>
#include <QRandomGenerator>
#include <QTimer>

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

/// Runs one store call and waits for its answer on this thread, at most
/// `timeoutMilliseconds`. Nothing on a timeout. The answer may arrive at
/// once or from the event loop; one arriving after the wait gave up is
/// dropped, since the state it writes to is shared, not on this stack.
template <typename T>
std::optional<core::Result<T>> waitFor(int timeoutMilliseconds,
                                       const std::function<void(core::Reply<T>)>& start) {
    struct State {
        std::optional<core::Result<T>> answer;
        QPointer<QEventLoop> loop;
    };
    const auto state = std::make_shared<State>();
    start([state](core::Result<T> answer) {
        state->answer = std::move(answer);
        if (state->loop) {
            state->loop->quit();
        }
    });
    if (state->answer.has_value()) {
        return std::move(state->answer);
    }
    QEventLoop loop;
    state->loop = &loop;
    QTimer::singleShot(timeoutMilliseconds, &loop, &QEventLoop::quit);
    loop.exec();
    state->loop = nullptr;
    return std::move(state->answer);
}

}  // namespace

KeyringProtector::KeyringProtector(std::unique_ptr<core::SecretStore> store,
                                   int timeoutMilliseconds)
    : store_(std::move(store)), timeoutMilliseconds_(timeoutMilliseconds) {}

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

void KeyringProtector::noteIfNotPersistent() const {
    if (warned_ || store_->persistent()) {
        return;
    }
    warned_ = true;
    qCWarning(lcKeyring) << "No credential service: download requests are kept in memory, so an"
                            " interrupted download cannot resume after Halo Preview restarts.";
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
    const auto answer = waitFor<std::monostate>(
        timeoutMilliseconds_, [this, &key, &value](core::Reply<std::monostate> reply) {
            store_->write(key, value, std::move(reply));
        });
    noteIfNotPersistent();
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
    const auto answer = waitFor<std::optional<QByteArray>>(
        timeoutMilliseconds_, [this, &key](core::Reply<std::optional<QByteArray>> reply) {
            store_->read(key, std::move(reply));
        });
    noteIfNotPersistent();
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
    const auto answer = waitFor<std::monostate>(
        timeoutMilliseconds_, [this, &key](core::Reply<std::monostate> reply) {
            store_->remove(key, std::move(reply));
        });
    if (!answer.has_value() || !answer->has_value()) {
        qCWarning(lcKeyring) << "a download request could not be removed from the keyring";
    }
}

}  // namespace halo::platform
