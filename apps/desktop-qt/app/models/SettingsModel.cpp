#include "models/SettingsModel.h"

#include "browse/CatalogPaging.h"
#include "subtitles/Languages.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QJsonObject>
#include <QUrl>

#include <algorithm>

namespace halo::app {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

/// The synced keys, as the server and the other clients spell them.
const QString kAudioKey = u"preferredAudioLang"_s;
const QString kSubtitleKey = u"preferredSubtitleLang"_s;
const QString kAutoplayKey = u"autoplayNextEpisode"_s;

QString errorText(const core::Error& error) {
    return error.message.isEmpty() ? QObject::tr("The server did not accept the change.")
                                   : error.message;
}

QVariantMap addonOf(const core::AddonEntry& entry, bool global) {
    return {{u"id"_s, entry.id},
            {u"name"_s, entry.manifest.value(u"name"_s).toString()},
            {u"url"_s, entry.transportUrl.value_or(QString())},
            {u"version"_s, entry.manifest.value(u"version"_s).toString()},
            {u"description"_s, entry.manifest.value(u"description"_s).toString()},
            {u"hidden"_s, entry.hideCatalogs},
            {u"global"_s, global}};
}

}  // namespace

SettingsModel::SettingsModel(AppData& data, AppSession& session, core::LocalPrefs& prefs,
                             core::downloads::DownloadService& engine, QSettings& settings,
                             QObject* parent)
    : QObject(parent),
      data_(data),
      session_(session),
      prefs_(prefs),
      engine_(engine),
      settings_(settings) {
    connect(&session_, &AppSession::accountChanged, this, &SettingsModel::changed);
    connect(&data_.settings, &core::SyncedSettings::changed, this, &SettingsModel::changed);
    connect(&data_.settings, &core::SyncedSettings::loadedChanged, this, &SettingsModel::changed);
    connect(&data_.addons, &core::AddonRepository::changed, this, &SettingsModel::addonsChanged);
    connect(&data_.session(), &core::SessionManager::stateChanged, this, &SettingsModel::changed);
}

bool SettingsModel::ready() const {
    return data_.settings.loaded() && data_.settings.payload().has_value();
}

QString SettingsModel::audioLanguage() const {
    return data_.settings.value().value(kAudioKey).toString();
}

QString SettingsModel::subtitleLanguage() const {
    return data_.settings.value().value(kSubtitleKey).toString();
}

bool SettingsModel::autoplayNextEpisode() const {
    // On unless the person turned it off.
    return data_.settings.value().value(kAutoplayKey).toBool(true);
}

QVariantList SettingsModel::languages() const {
    QVariantList list;
    list.append(QVariantMap{{u"code"_s, QString()}, {u"label"_s, tr("First track")}});
    for (const core::LanguageOption& option : core::languageOptions()) {
        list.append(QVariantMap{{u"code"_s, option.code}, {u"label"_s, option.label}});
    }
    return list;
}

QVariantList SettingsModel::addons() const {
    QVariantList list;
    const core::AddonsResponse& all = data_.addons.addons();
    for (const core::AddonEntry& entry : all.global) {
        list.append(addonOf(entry, true));
    }
    for (const core::AddonEntry& entry : all.user) {
        if (!entry.providedGlobally) {
            list.append(addonOf(entry, false));
        }
    }
    return list;
}

QString SettingsModel::version() const {
    return QCoreApplication::applicationVersion();
}

QString SettingsModel::serverUrl() const {
    return data_.session().serverUrl();
}

void SettingsModel::saveSynced(const QJsonObject& patch) {
    data_.settings.update(patch, [this](core::Result<std::monostate> answer) {
        if (!answer.has_value()) {
            emit actionFinished(u"settings"_s, errorText(answer.error()));
        }
    });
}

void SettingsModel::setAudioLanguage(const QString& code) {
    saveSynced({{kAudioKey, code.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(code)}});
}

void SettingsModel::setSubtitleLanguage(const QString& code) {
    saveSynced({{kSubtitleKey, code.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(code)}});
}

bool SettingsModel::isAdmin() const {
    return session_.me().has_value() && session_.me()->isAdmin;
}

QString SettingsModel::catalogLanguage() const {
    return data_.settings.value().value(u"catalogLanguage"_s).toString();
}

QStringList SettingsModel::catalogLanguages() const {
    // What the first language row among the add-ons' catalogs offers.
    for (const core::BrowsableCatalog& catalog :
         core::browsableCatalogs(data_.addons.effective())) {
        const QStringList choices = core::languageChoices(catalog.catalog);
        if (!choices.isEmpty()) {
            return choices;
        }
    }
    return {};
}

void SettingsModel::setCatalogLanguage(const QString& language) {
    saveSynced({{u"catalogLanguage"_s,
                 language.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(language)}});
}

QString SettingsModel::subtitleFont() const {
    return data_.settings.value().value(u"subtitleFontFamily"_s).toString();
}

int SettingsModel::subtitleScale() const {
    return std::clamp(data_.settings.value().value(u"subtitleScalePercent"_s).toInt(100), 50, 200);
}

int SettingsModel::subtitleOutline() const {
    const QString outline = data_.settings.value().value(u"subtitleOutline"_s).toString();
    const QStringList steps{u"none"_s, u"thin"_s, u"normal"_s, u"thick"_s};
    const int found = steps.indexOf(outline);
    return found < 0 ? 2 : found;
}

bool SettingsModel::subtitleShadow() const {
    return data_.settings.value().value(u"subtitleShadow"_s).toBool(true);
}

void SettingsModel::setSubtitleFont(const QString& family) {
    saveSynced({{u"subtitleFontFamily"_s,
                 family.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(family)}});
}

void SettingsModel::setSubtitleScale(int percent) {
    saveSynced({{u"subtitleScalePercent"_s, std::clamp(percent, 50, 200)}});
}

void SettingsModel::setSubtitleOutline(int step) {
    const QStringList steps{u"none"_s, u"thin"_s, u"normal"_s, u"thick"_s};
    saveSynced({{u"subtitleOutline"_s, steps.value(std::clamp(step, 0, 3))}});
}

void SettingsModel::setSubtitleShadow(bool on) {
    saveSynced({{u"subtitleShadow"_s, on}});
}

void SettingsModel::setAutoplayNextEpisode(bool on) {
    saveSynced({{kAutoplayKey, on}});
}

void SettingsModel::setHardwareDecoding(bool on) {
    prefs_.setHardwareDecoding(on);
    emit changed();
}

void SettingsModel::setSubtitleTrackStyling(bool on) {
    prefs_.setSubtitleTrackStyling(on);
    emit changed();
}

void SettingsModel::setDiscordPresence(bool on) {
    prefs_.setDiscordPresence(on);
    emit changed();
}

void SettingsModel::setResumePlayback(bool on) {
    prefs_.setResumePlayback(on);
    emit changed();
}

QStringList SettingsModel::ownUrls() const {
    QStringList urls;
    for (const core::AddonEntry& entry : data_.addons.addons().user) {
        if (!entry.providedGlobally && entry.transportUrl.has_value()) {
            urls.append(*entry.transportUrl);
        }
    }
    return urls;
}

void SettingsModel::editOwnList(const std::function<QStringList(const QStringList&)>& edit) {
    // A save replaces the whole list, so it is built from the list as the
    // server has it now: another device may have added one since this copy.
    data_.addons.refresh([this, edit](core::Result<std::monostate> read) {
        if (!read.has_value()) {
            emit actionFinished(u"addons"_s, errorText(read.error()));
            return;
        }
        const QStringList current = ownUrls();
        const QStringList next = edit(current);
        if (next == current) {
            emit actionFinished(u"addons"_s, QString());
            return;
        }
        data_.addons.setOwn(next, [this](core::Result<std::monostate> saved) {
            emit actionFinished(u"addons"_s,
                                saved.has_value() ? QString() : errorText(saved.error()));
        });
    });
}

void SettingsModel::editGlobalList(const std::function<QStringList(const QStringList&)>& edit) {
    if (!isAdmin()) {
        emit actionFinished(u"addons"_s, tr("Only the server's admin can change these."));
        return;
    }
    data_.addons.refresh([this, edit](core::Result<std::monostate> read) {
        if (!read.has_value()) {
            emit actionFinished(u"addons"_s, errorText(read.error()));
            return;
        }
        QStringList current;
        for (const core::AddonEntry& entry : data_.addons.addons().global) {
            if (entry.transportUrl.has_value()) {
                current.append(*entry.transportUrl);
            }
        }
        const QStringList next = edit(current);
        if (next == current) {
            emit actionFinished(u"addons"_s, QString());
            return;
        }
        data_.addons.setGlobal(next, [this](core::Result<std::monostate> saved) {
            emit actionFinished(u"addons"_s,
                                saved.has_value() ? QString() : errorText(saved.error()));
        });
    });
}

void SettingsModel::addAddon(const QString& url, bool forEveryone) {
    const QString trimmed = url.trimmed();
    const QUrl parsed(trimmed);
    if (!parsed.isValid() || (parsed.scheme() != u"https"_s && parsed.scheme() != u"http"_s) ||
        parsed.host().isEmpty()) {
        emit actionFinished(u"addons"_s,
                            tr("Paste the add-on's address (it ends in manifest.json)."));
        return;
    }
    const auto add = [trimmed](const QStringList& current) {
        QStringList next = current;
        if (!next.contains(trimmed)) {
            next.append(trimmed);
        }
        return next;
    };
    if (forEveryone) {
        editGlobalList(add);
    } else {
        editOwnList(add);
    }
}

void SettingsModel::removeAddon(const QString& url, bool forEveryone) {
    const auto remove = [url](const QStringList& current) {
        QStringList next = current;
        next.removeAll(url);
        return next;
    };
    if (forEveryone) {
        editGlobalList(remove);
    } else {
        editOwnList(remove);
    }
}

void SettingsModel::setCatalogsHidden(const QString& addonId, bool hidden, bool global) {
    core::HaloClient* const client = data_.client();
    if (client == nullptr) {
        return;
    }
    const auto done = [this](core::Result<std::monostate> answer) {
        if (!answer.has_value()) {
            emit actionFinished(u"addons"_s, errorText(answer.error()));
        }
        data_.addons.refresh();
    };
    static_cast<void>(global ? client->patchGlobalAddon(addonId, hidden, done)
                             : client->patchAddon(addonId, hidden, done));
}

void SettingsModel::openDownloadFolder() const {
    QDir().mkpath(engine_.downloadRoot());
    QDesktopServices::openUrl(QUrl::fromLocalFile(engine_.downloadRoot()));
}

void SettingsModel::setDownloadFolder(const QUrl& folder) {
    const QString path = QDir::cleanPath(folder.toLocalFile());
    if (path.isEmpty() || !folder.isLocalFile()) {
        emit actionFinished(u"downloads"_s, tr("Choose a folder on this PC."));
        return;
    }
    if (!engine_.setDownloadRoot(path)) {
        emit actionFinished(u"downloads"_s, tr("Halo cannot save videos in that folder."));
        return;
    }
    // Kept for the next launch, with the folders downloads already live in.
    settings_.setValue(u"downloads/folder"_s, engine_.downloadRoot());
    QStringList former = engine_.approvedRoots();
    former.removeAll(engine_.downloadRoot());
    settings_.setValue(u"downloads/former"_s, former);
    emit downloadFolderChanged();
    emit actionFinished(u"downloads"_s, QString());
}

}  // namespace halo::app
