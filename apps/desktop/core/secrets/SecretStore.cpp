#include "secrets/SecretStore.h"

#include <QEventLoop>
#include <QLoggingCategory>
#include <QTimer>

#include <keychain.h>
#include <utility>

namespace halo::core {

namespace {

Q_LOGGING_CATEGORY(lcSecrets, "halo.secrets")

/// Delivers `result` from the event loop, as every callback is.
template <typename T>
void deliver(Reply<T> reply, Result<T> result) {
    QTimer::singleShot(0, [reply = std::move(reply), result = std::move(result)]() mutable {
        reply(std::move(result));
    });
}

/// The credential service itself is missing, as opposed to one request to it
/// failing: the one reason to stop trying it for the rest of the run. Any
/// other failure fails that request only, so a value that was not saved is
/// never reported as saved.
///
/// Windows reports every failure of one entry as `OtherError` (a value over
/// the store's 2560-byte limit too), so there it never means the service is
/// missing. A Linux desktop without a keyring answers `OtherError` because
/// the Secret Service's D-Bus name is not there, so there it does.
bool serviceUnavailable(QKeychain::Error error) {
    if (error == QKeychain::NoBackendAvailable || error == QKeychain::NotImplemented) {
        return true;
    }
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
    return false;
#else
    return error == QKeychain::OtherError;
#endif
}

Error storageError(const QKeychain::Job& job) {
    return Error{ErrorKind::Storage, job.errorString()};
}

}  // namespace

void MemorySecretStore::read(const QString& key, Reply<std::optional<QByteArray>> reply) {
    const auto found = values_.find(key);
    deliver<std::optional<QByteArray>>(std::move(reply), found == values_.end()
                                                             ? std::optional<QByteArray>()
                                                             : std::optional(found->second));
}

void MemorySecretStore::write(const QString& key, const QByteArray& value,
                              Reply<std::monostate> reply) {
    values_.insert_or_assign(key, value);
    deliver<std::monostate>(std::move(reply), std::monostate{});
}

void MemorySecretStore::remove(const QString& key, Reply<std::monostate> reply) {
    values_.erase(key);
    deliver<std::monostate>(std::move(reply), std::monostate{});
}

KeychainSecretStore::KeychainSecretStore(QString service) : service_(std::move(service)) {}

KeychainSecretStore::~KeychainSecretStore() = default;

// Windows' credential store files an entry under its key alone and ignores
// the service name, so the service goes into the key: otherwise two services
// (or another program using the same key) would share one entry.
QString KeychainSecretStore::entryKey(const QString& key) const {
    return service_ + u'/' + key;
}

void KeychainSecretStore::fallBack(const QKeychain::Job& job) {
    if (std::exchange(fellBack_, true)) {
        return;
    }
    // Sign-ins then last until the app quits: worth one line in the log,
    // which is otherwise the only sign of a keyring that cannot be reached.
    qCWarning(lcSecrets).noquote()
        << "the system's credential store is unavailable (" + job.errorString() +
               "); sign-ins are kept until Halo quits";
}

void KeychainSecretStore::started(QKeychain::Job& job) {
    ++pending_;
    QObject::connect(&job, &QKeychain::Job::finished, &job, [this] { --pending_; });
}

void KeychainSecretStore::waitUntilIdle(int milliseconds) {
    if (pending_ == 0) {
        return;
    }
    QEventLoop loop;
    QTimer deadline;
    deadline.setSingleShot(true);
    QObject::connect(&deadline, &QTimer::timeout, &loop, &QEventLoop::quit);
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, &loop, [this, &loop] {
        if (pending_ == 0) {
            loop.quit();
        }
    });
    deadline.start(milliseconds);
    poll.start(10);
    loop.exec();
}

void KeychainSecretStore::read(const QString& key, Reply<std::optional<QByteArray>> reply) {
    if (fellBack_) {
        memory_.read(key, std::move(reply));
        return;
    }
    auto* const job =
        new QKeychain::ReadPasswordJob(service_);  // NOLINT(cppcoreguidelines-owning-memory)
    job->setAutoDelete(true);
    started(*job);
    job->setKey(entryKey(key));
    QObject::connect(job, &QKeychain::Job::finished, job,
                     [this, key, reply = std::move(reply)](QKeychain::Job* finished) mutable {
                         const auto* const read =
                             static_cast<QKeychain::ReadPasswordJob*>(finished);
                         if (read->error() == QKeychain::NoError) {
                             reply(std::optional<QByteArray>(read->binaryData()));
                             return;
                         }
                         if (read->error() == QKeychain::EntryNotFound) {
                             reply(std::optional<QByteArray>());
                             return;
                         }
                         if (serviceUnavailable(read->error())) {
                             fallBack(*finished);
                             memory_.read(key, std::move(reply));
                             return;
                         }
                         reply(std::unexpected(storageError(*read)));
                     });
    job->start();
}

void KeychainSecretStore::write(const QString& key, const QByteArray& value,
                                Reply<std::monostate> reply) {
    if (fellBack_) {
        memory_.write(key, value, std::move(reply));
        return;
    }
    auto* const job =
        new QKeychain::WritePasswordJob(service_);  // NOLINT(cppcoreguidelines-owning-memory)
    job->setAutoDelete(true);
    started(*job);
    job->setKey(entryKey(key));
    job->setBinaryData(value);
    QObject::connect(
        job, &QKeychain::Job::finished, job,
        [this, key, value, reply = std::move(reply)](QKeychain::Job* finished) mutable {
            if (finished->error() == QKeychain::NoError) {
                reply(std::monostate{});
                return;
            }
            if (serviceUnavailable(finished->error())) {
                fallBack(*finished);
                memory_.write(key, value, std::move(reply));
                return;
            }
            reply(std::unexpected(storageError(*finished)));
        });
    job->start();
}

void KeychainSecretStore::remove(const QString& key, Reply<std::monostate> reply) {
    // Forgetting always reaches the system store too: an entry written there
    // before the service failed must not come back at the next launch.
    memory_.remove(key, [](Result<std::monostate>) {});
    auto* const job =
        new QKeychain::DeletePasswordJob(service_);  // NOLINT(cppcoreguidelines-owning-memory)
    job->setAutoDelete(true);
    started(*job);
    job->setKey(entryKey(key));
    QObject::connect(job, &QKeychain::Job::finished, job,
                     [this, reply = std::move(reply)](QKeychain::Job* finished) mutable {
                         if (finished->error() == QKeychain::NoError ||
                             finished->error() == QKeychain::EntryNotFound) {
                             reply(std::monostate{});
                             return;
                         }
                         // Without a service there is nothing kept there to forget.
                         if (serviceUnavailable(finished->error())) {
                             fallBack(*finished);
                             reply(std::monostate{});
                             return;
                         }
                         reply(std::unexpected(storageError(*finished)));
                     });
    job->start();
}

}  // namespace halo::core
