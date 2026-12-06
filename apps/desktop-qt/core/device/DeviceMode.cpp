#include "device/DeviceMode.h"

#include "auth/DefaultAddons.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QPointer>
#include <QTimer>
#include <QUuid>

#include <utility>

namespace halo::core::device {

namespace {

Q_LOGGING_CATEGORY(lcDeviceMode, "halo.device")

using Qt::Literals::StringLiterals::operator""_s;

constexpr int kProfileVersion = 1;

}  // namespace

DeviceMode::DeviceMode(Options options, QObject* parent)
    : QObject(parent),
      store_(std::move(options.directory), options.protector),
      transport_(std::move(options.transport)),
      tmdbCredential_(std::move(options.tmdbCredential)),
      onTmdbRefused_(std::move(options.onTmdbRefused)),
      now_(options.now ? std::move(options.now)
                       : std::function<qint64()>([] { return QDateTime::currentMSecsSinceEpoch(); })) {}

DeviceMode::~DeviceMode() = default;

void DeviceMode::open(Reply<bool> reply) {
    QPointer<DeviceMode> self(this);
    store_.open([self, reply = std::move(reply)](Result<std::monostate> opened) {
        if (self == nullptr) {
            return;
        }
        if (!opened) {
            reply(std::unexpected(opened.error()));
            return;
        }
        if (self->backend_ == nullptr) {
            self->backend_ = std::make_unique<DeviceBackend>(DeviceBackend::Options{
                &self->store_, self->transport_, addons::AddonResolver::kDefaultTimeoutMilliseconds,
                self->now_, {}, self->tmdbCredential_, self->onTmdbRefused_});
        }
        if (self->store_.state(DeviceCollection::Profile) == DocumentState::Unreadable) {
            qCWarning(lcDeviceMode) << "the profile of Halo without an account could not be read";
        }
        reply(self->hasProfile());
    });
}

QString DeviceMode::profileId() const {
    const std::optional<QJsonObject> profile = store_.document(DeviceCollection::Profile);
    if (!profile.has_value() || profile->value(u"version"_s).toInt() != kProfileVersion ||
        !profile->value(u"createdAt"_s).isDouble()) {
        return {};
    }
    return profile->value(u"id"_s).toString();
}

bool DeviceMode::hasProfile() const {
    return !profileId().isEmpty();
}

QString DeviceMode::downloadOwner() const {
    const QString id = profileId();
    if (id.isEmpty()) {
        return {};
    }
    // The same partition naming as an account's (`<server>:<account>`);
    // "device" is never a server's address.
    return QString::fromLatin1(
        QCryptographicHash::hash((u"device:"_s + id).toUtf8(), QCryptographicHash::Sha256).toHex());
}

void DeviceMode::start(Reply<std::monostate> reply) {
    if (!hasProfile()) {
        // An earlier profile is resumed when there is one: its data may still
        // be waiting to move into an account.
        const Result<std::monostate> written = store_.write(
            DeviceCollection::Profile,
            QJsonObject{{u"version"_s, kProfileVersion},
                        {u"id"_s, QUuid::createUuid().toString(QUuid::WithoutBraces)},
                        {u"createdAt"_s, static_cast<double>(now_())}});
        if (!written) {
            QTimer::singleShot(0, [reply = std::move(reply), error = written.error()] {
                reply(std::unexpected(error));
            });
            return;
        }
        emit profileChanged();
    }
    topUpAddons(std::move(reply));
}

void DeviceMode::topUpAddons(Reply<std::monostate> reply) {
    if (backend_ == nullptr) {
        QTimer::singleShot(0, [reply = std::move(reply)] { reply(std::monostate{}); });
        return;
    }
    QPointer<DeviceMode> self(this);
    static_cast<void>(backend_->getAddons([self, reply = std::move(reply)](
                                              Result<AddonsResponse> addons) {
        if (self == nullptr || self->backend_ == nullptr) {
            return;
        }
        if (!addons) {
            qCWarning(lcDeviceMode) << "the add-on list could not be read:" << describe(addons.error());
            reply(std::monostate{});
            return;
        }
        QStringList installed;
        for (const AddonEntry& addon : addons->user) {
            installed.append(addon.transportUrl.value_or(QString()));
        }
        QStringList wanted = installed;
        for (const QString& url : defaultAddonUrls()) {
            if (!installed.contains(url)) {
                wanted.append(url);
            }
        }
        if (wanted.size() == installed.size()) {
            reply(std::monostate{});
            return;
        }
        static_cast<void>(self->backend_->putAddons(
            wanted, [reply](Result<QList<AddonEntry>> done) {
                if (!done) {
                    // The next start tries again.
                    qCInfo(lcDeviceMode) << "the built-in add-ons could not be added:"
                                         << describe(done.error());
                }
                reply(std::monostate{});
            }));
    }));
}

void DeviceMode::clearMovedRecords() {
    store_.clear({DeviceCollection::Library, DeviceCollection::WatchStates,
                  DeviceCollection::Settings});
}

void DeviceMode::forget() {
    store_.clear(allDeviceCollections());
    emit profileChanged();
}

}  // namespace halo::core::device
