#include "device/DeviceStore.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QLoggingCategory>
#include <QMutexLocker>
#include <QPointer>
#include <QSaveFile>

#include <utility>

namespace halo::core::device {

namespace {

Q_LOGGING_CATEGORY(lcDevice, "halo.device")

using Qt::Literals::StringLiterals::operator""_s;

/// Far above a heavy user's library and history; a file past it is not ours.
constexpr qint64 kMaxDocumentBytes = 32LL * 1024 * 1024;

QString fileNameOf(DeviceCollection collection) {
    switch (collection) {
    case DeviceCollection::Profile:
        return u"profile.json"_s;
    case DeviceCollection::Addons:
        return u"addons.json"_s;
    case DeviceCollection::Library:
        return u"library.json"_s;
    case DeviceCollection::WatchStates:
        return u"watch-states.json"_s;
    case DeviceCollection::Settings:
        return u"settings.json"_s;
    }
    return u"unknown.json"_s;
}

Error storageError(const QString& message) {
    return Error{ErrorKind::Storage, message};
}

/// The add-on document as written: URLs out of the entries, sealed together.
Result<QJsonObject> sealAddons(const QJsonObject& document,
                               const downloads::DataProtector* protector) {
    if (protector == nullptr) {
        return std::unexpected(storageError(u"no way to protect the add-on list here"_s));
    }
    QJsonArray urls;
    QJsonArray entries;
    for (const QJsonValue& value : document.value(u"addons"_s).toArray()) {
        QJsonObject entry = value.toObject();
        urls.append(entry.take(u"transportUrl"_s));
        entries.append(entry);
    }
    const std::optional<QByteArray> sealed =
        protector->protect(QJsonDocument(urls).toJson(QJsonDocument::Compact));
    if (!sealed.has_value()) {
        return std::unexpected(storageError(u"the add-on list could not be protected"_s));
    }
    QJsonObject written = document;
    written.insert(u"addons"_s, entries);
    written.insert(u"sealedUrls"_s, QString::fromLatin1(sealed->toBase64()));
    return written;
}

/// The add-on document as kept in memory, or nothing when its sealed part
/// cannot be opened or does not match its entries.
std::optional<QJsonObject> unsealAddons(const QJsonObject& written,
                                        const downloads::DataProtector* protector) {
    if (protector == nullptr) {
        return std::nullopt;
    }
    const QJsonValue sealedValue = written.value(u"sealedUrls"_s);
    if (!sealedValue.isString()) {
        return std::nullopt;
    }
    const std::optional<QByteArray> plain =
        protector->unprotect(QByteArray::fromBase64(sealedValue.toString().toLatin1()));
    if (!plain.has_value()) {
        return std::nullopt;
    }
    QJsonParseError error{};
    const QJsonDocument urls = QJsonDocument::fromJson(*plain, &error);
    const QJsonArray entries = written.value(u"addons"_s).toArray();
    if (error.error != QJsonParseError::NoError || !urls.isArray() ||
        urls.array().size() != entries.size()) {
        return std::nullopt;
    }
    QJsonArray joined;
    for (qsizetype i = 0; i < entries.size(); ++i) {
        const QJsonValue url = urls.array().at(i);
        if (!url.isString()) {
            return std::nullopt;
        }
        QJsonObject entry = entries.at(i).toObject();
        entry.insert(u"transportUrl"_s, url);
        joined.append(entry);
    }
    QJsonObject document = written;
    document.remove(u"sealedUrls"_s);
    document.insert(u"addons"_s, joined);
    return document;
}

}  // namespace

QList<DeviceCollection> allDeviceCollections() {
    return {DeviceCollection::Profile, DeviceCollection::Addons, DeviceCollection::Library,
            DeviceCollection::WatchStates, DeviceCollection::Settings};
}

// ------------------------------------------------------------------ Files

DeviceFiles::DeviceFiles(QString directory, const downloads::DataProtector* protector)
    : directory_(std::move(directory)), protector_(protector) {}

QString DeviceFiles::pathOf(DeviceCollection collection) const {
    return directory_ + u'/' + fileNameOf(collection);
}

DeviceFiles::Read DeviceFiles::read(DeviceCollection collection) const {
    QFile file(pathOf(collection));
    if (!file.exists()) {
        return {};
    }
    if (file.size() > kMaxDocumentBytes || !file.open(QIODevice::ReadOnly)) {
        return {DocumentState::Unreadable, {}};
    }
    QJsonParseError error{};
    const QJsonDocument parsed = QJsonDocument::fromJson(file.readAll(), &error);
    if (error.error != QJsonParseError::NoError || !parsed.isObject()) {
        return {DocumentState::Unreadable, {}};
    }
    if (collection != DeviceCollection::Addons) {
        return {DocumentState::Present, parsed.object()};
    }
    const std::optional<QJsonObject> addons = unsealAddons(parsed.object(), protector_);
    if (!addons.has_value()) {
        return {DocumentState::Unreadable, {}};
    }
    return {DocumentState::Present, *addons};
}

Result<std::monostate> DeviceFiles::write(DeviceCollection collection,
                                          const QJsonObject& document) const {
    QJsonObject written = document;
    if (collection == DeviceCollection::Addons) {
        Result<QJsonObject> sealed = sealAddons(document, protector_);
        if (!sealed) {
            return std::unexpected(std::move(sealed.error()));
        }
        written = std::move(*sealed);
    }
    if (!QDir().mkpath(directory_)) {
        return std::unexpected(storageError(u"could not make %1"_s.arg(directory_)));
    }
    QSaveFile file(pathOf(collection));
    if (!file.open(QIODevice::WriteOnly)) {
        return std::unexpected(storageError(file.errorString()));
    }
    const QByteArray bytes = QJsonDocument(written).toJson(QJsonDocument::Compact);
    if (file.write(bytes) != bytes.size() || !file.commit()) {
        return std::unexpected(storageError(file.errorString()));
    }
    return std::monostate{};
}

Result<std::monostate> DeviceFiles::remove(DeviceCollection collection) const {
    QFile file(pathOf(collection));
    if (file.exists() && !file.remove()) {
        return std::unexpected(storageError(file.errorString()));
    }
    return std::monostate{};
}

// ------------------------------------------------------------------ Store

/// The writes waiting for the writer thread: the newest document of each
/// collection, or its removal.
struct DeviceStore::Pending {
    struct Change {
        bool remove = false;
        QJsonObject document;
    };
    QMutex mutex;
    QHash<DeviceCollection, Change> changes;
};

DeviceStore::DeviceStore(QString directory, const downloads::DataProtector* protector,
                         QObject* parent)
    : QObject(parent),
      files_(std::make_shared<const DeviceFiles>(std::move(directory), protector)),
      pending_(std::make_shared<Pending>()) {
    // One thread: changes reach the disk in the order they were made.
    writer_.setMaxThreadCount(1);
    writer_.setExpiryTimeout(-1);
}

DeviceStore::~DeviceStore() {
    flush();
}

void DeviceStore::open(Reply<std::monostate> reply) {
    const quint64 run = ++openRun_;
    // The writer runs one task at a time in order, so this read comes after
    // every change made before it.
    QPointer<DeviceStore> self(this);
    std::shared_ptr<const DeviceFiles> files = files_;
    writer_.start([self, files, run, reply = std::move(reply)] {
        QHash<DeviceCollection, DeviceFiles::Read> documents;
        for (const DeviceCollection collection : allDeviceCollections()) {
            documents.insert(collection, files->read(collection));
        }
        if (self == nullptr) {
            return;
        }
        QMetaObject::invokeMethod(
            self.data(),
            [self, run, documents = std::move(documents), reply]() mutable {
                if (self == nullptr || run != self->openRun_) {
                    return;
                }
                self->documents_ = std::move(documents);
                self->open_ = true;
                reply(std::monostate{});
            },
            Qt::QueuedConnection);
    });
}

DocumentState DeviceStore::state(DeviceCollection collection) const {
    return documents_.value(collection).state;
}

std::optional<QJsonObject> DeviceStore::document(DeviceCollection collection) const {
    const auto found = documents_.constFind(collection);
    if (found == documents_.constEnd() || found->state != DocumentState::Present) {
        return std::nullopt;
    }
    return found->document;
}

Result<std::monostate> DeviceStore::write(DeviceCollection collection,
                                          const QJsonObject& document) {
    if (state(collection) == DocumentState::Unreadable) {
        return std::unexpected(
            storageError(u"the saved %1 could not be read"_s.arg(fileNameOf(collection))));
    }
    documents_.insert(collection, {DocumentState::Present, document});
    {
        QMutexLocker lock(&pending_->mutex);
        pending_->changes.insert(collection, {false, document});
    }
    schedule(collection);
    return std::monostate{};
}

void DeviceStore::clear(const QList<DeviceCollection>& collections) {
    for (const DeviceCollection collection : collections) {
        documents_.insert(collection, {DocumentState::Missing, {}});
        {
            QMutexLocker lock(&pending_->mutex);
            pending_->changes.insert(collection, {true, {}});
        }
        schedule(collection);
    }
}

void DeviceStore::schedule(DeviceCollection collection) {
    QPointer<DeviceStore> self(this);
    std::shared_ptr<const DeviceFiles> files = files_;
    std::shared_ptr<Pending> pending = pending_;
    writer_.start([self, files, pending, collection] {
        Pending::Change change;
        {
            QMutexLocker lock(&pending->mutex);
            const auto found = pending->changes.find(collection);
            // Already made by an earlier task that took the newest change.
            if (found == pending->changes.end()) {
                return;
            }
            change = std::move(*found);
            pending->changes.erase(found);
        }
        const Result<std::monostate> done =
            change.remove ? files->remove(collection) : files->write(collection, change.document);
        if (done) {
            return;
        }
        qCWarning(lcDevice) << "could not save" << fileNameOf(collection) << ":"
                            << done.error().message;
        if (self == nullptr) {
            return;
        }
        QMetaObject::invokeMethod(
            self.data(),
            [self, collection, message = done.error().message] {
                if (self != nullptr) {
                    emit self->writeFailed(collection, message);
                }
            },
            Qt::QueuedConnection);
    });
}

void DeviceStore::flush() {
    writer_.waitForDone();
}

}  // namespace halo::core::device
