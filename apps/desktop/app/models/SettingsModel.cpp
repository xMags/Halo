#include "models/SettingsModel.h"

#include "addons/AddonList.h"
#include "addons/AddonProtocol.h"
#include "addons/AddonSummary.h"
#include "addons/TurnedOffAddons.h"
#include "auth/DefaultAddons.h"
#include "browse/CatalogPaging.h"
#include "subtitles/Languages.h"
#include "subtitles/SubtitleLook.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QElapsedTimer>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QPointer>
#include <QTimer>
#include <QUrl>

#include <algorithm>
#include <memory>

namespace halo::app {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

/// The synced keys, as the server and the other clients spell them.
const QString kAudioKey = u"preferredAudioLang"_s;
const QString kSubtitleKey = u"preferredSubtitleLang"_s;
const QString kAutoplayKey = u"autoplayNextEpisode"_s;
const QString kSecondaryAudioKey = u"secondaryAudioLang"_s;
const QString kSecondarySubtitleKey = u"secondarySubtitleLang"_s;

/// An FFmpeg codec name as people know it ("hevc" is "HEVC").
QString codecDisplayName(const QString& codec) {
    static const QHash<QString, QString> names{
        {u"h264"_s, u"H.264"_s},   {u"hevc"_s, u"HEVC"_s},     {u"av1"_s, u"AV1"_s},
        {u"vp9"_s, u"VP9"_s},      {u"vp8"_s, u"VP8"_s},       {u"vc1"_s, u"VC-1"_s},
        {u"mpeg2video"_s, u"MPEG-2"_s}, {u"mpeg4"_s, u"MPEG-4"_s}, {u"prores"_s, u"ProRes"_s},
        {u"ffv1"_s, u"FFV1"_s},    {u"wmv3"_s, u"WMV"_s},
    };
    return names.value(codec, codec.toUpper());
}

/// A language code to save: null clears it.
QJsonValue codeValue(const QString& code) {
    return code.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(code);
}

QString errorText(const core::Error& error) {
    return error.message.isEmpty() ? QObject::tr("The server did not accept the change.")
                                   : error.message;
}

/// The add-on's own logo, from the web only: a manifest is untrusted, and a
/// file or data address has no business in it. Empty when it has none.
QString webLogoOf(const QJsonObject& manifest) {
    const QUrl logo(manifest.value(u"logo"_s).toString());
    const bool web = logo.isValid() && (logo.scheme() == u"https"_s || logo.scheme() == u"http"_s);
    return web ? logo.toString() : QString();
}

/// What the add-on adds, read from what its manifest declares, never from
/// its description: `kinds` ("catalog", "meta", "stream", "subtitles"),
/// `forLine`, `catalogNames` and `catalogCount`.
void insertSummary(QVariantMap& into, const QJsonObject& manifest) {
    const core::addons::AddonSummary summary = core::addons::summarizeAddon(manifest);
    into.insert(u"kinds"_s, summary.kinds);
    into.insert(u"forLine"_s, summary.forLine);
    into.insert(u"catalogNames"_s, summary.catalogNames);
    into.insert(u"catalogCount"_s, summary.catalogCount);
}

/// One entry of SettingsModel.addons. `hiddenByViewer`: one for everyone
/// that the viewer has taken off their own Home.
/// `turnedOff`: the viewer turned it off, so Halo does not use it for them.
QVariantMap addonOf(const core::AddonEntry& entry, bool global, bool hiddenByViewer, bool turnedOff) {
    const QString url = entry.transportUrl.value_or(QString());
    // The admin installs this same add-on for everyone, so the server skips
    // this copy; it comes back into use if the global one is removed.
    // Without an account, the copy can instead be one another installed
    // add-on provides (`providedBy` names it).
    const bool shadowed = !global && entry.providedGlobally;
    const QString shadowedNote =
        !shadowed ? QString()
        : entry.providedBy.isEmpty()
            ? QObject::tr("Not in use: also installed for everyone")
            : QObject::tr("Not in use: %1 provides it").arg(entry.providedBy);
    const bool builtIn = !global && core::defaultAddonUrls().contains(url);
    const bool hasSettings = !core::addons::configureUrl(url, entry.manifest).isEmpty();
    // Why the add-on cannot be configured here, shown on the greyed button.
    QString configureNote;
    if (global) {
        configureNote = QObject::tr("Add-ons for everyone are set up on the server");
    } else if (builtIn) {
        configureNote = QObject::tr("Built-in add-ons stay as they are");
    } else if (shadowed) {
        configureNote = shadowedNote;
    } else if (!hasSettings) {
        configureNote = QObject::tr("This add-on has no settings page");
    }
    QVariantMap addon{{u"id"_s, entry.id},
            {u"name"_s, entry.manifest.value(u"name"_s).toString()},
            {u"url"_s, entry.transportUrl.value_or(QString())},
            {u"version"_s, entry.manifest.value(u"version"_s).toString()},
            {u"description"_s, entry.manifest.value(u"description"_s).toString()},
            {u"hidden"_s, entry.hideCatalogs || hiddenByViewer},
            // Its Home switch moves: always on your own; on one for everyone it
            // is only your Home, unless the server hides it for everyone.
            {u"homeSwitchable"_s, !global || !entry.hideCatalogs},
            {u"turnedOff"_s, turnedOff},
            // Cinemeta and OpenSubtitles stay on, and a copy the server's stands
            // in for is not in use either way.
            {u"canTurnOff"_s, !core::addons::isAlwaysOn(entry.manifest) && !shadowed},
            {u"logo"_s, webLogoOf(entry.manifest)},
            {u"global"_s, global},
            {u"shadowed"_s, shadowed},
            {u"shadowedNote"_s, shadowedNote},
            // One of the add-ons every account carries (Cinemeta,
            // OpenSubtitles, The Movie Database): Halo needs them to browse
            // at all, so the viewer's own copy cannot be removed.
            {u"builtIn"_s, builtIn},
            {u"configurable"_s, configureNote.isEmpty()},
            {u"configureNote"_s, configureNote},
            // A hidden add-on comes back with its catalogs stripped, so the
            // flag alone says the switch is still wanted.
            {u"hasCatalogs"_s, !shadowed && (!entry.manifest.value(u"catalogs"_s).toArray().isEmpty() ||
                                             entry.hideCatalogs)}};
    insertSummary(addon, entry.manifest);
    return addon;
}

}  // namespace

SettingsModel::SettingsModel(AppData& data, AppSession& session, core::LocalPrefs& prefs,
                             core::downloads::DownloadService& engine, QSettings& settings,
                             std::shared_ptr<core::HttpTransport> transport, QObject* parent)
    : QObject(parent),
      data_(data),
      session_(session),
      prefs_(prefs),
      appliedInterfaceScale_(prefs.interfaceScale()),
      engine_(engine),
      settings_(settings),
      allowance_(data),
      resolver_(core::addons::AddonResolver::Options{
          std::move(transport), core::addons::AddonResolver::kDefaultTimeoutMilliseconds,
          [] { return QDateTime::currentMSecsSinceEpoch(); }}) {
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

QString SettingsModel::secondaryAudioLanguage() const {
    return data_.settings.value().value(kSecondaryAudioKey).toString();
}

QString SettingsModel::secondarySubtitleLanguage() const {
    return data_.settings.value().value(kSecondarySubtitleKey).toString();
}

bool SettingsModel::subtitlePreferredOnly() const {
    return data_.settings.value().value(u"subtitlePreferredOnly"_s).toBool(false);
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
        list.append(addonOf(entry, true, data_.addons.hiddenGlobalCatalogs().contains(entry.id),
                            core::addons::isTurnedOff(entry.id, entry.manifest, data_.addons.turnedOff())));
    }
    // Your own, shadowed ones too: they are listed greyed, since they come
    // back into use if the global copy goes.
    for (const core::AddonEntry& entry : all.user) {
        list.append(addonOf(entry, false, false,
                            !entry.providedGlobally &&
                                core::addons::isTurnedOff(entry.id, entry.manifest, data_.addons.turnedOff())));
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

void SettingsModel::setSecondaryAudioLanguage(const QString& code) {
    saveSynced({{kSecondaryAudioKey, codeValue(code)}});
}

void SettingsModel::setSecondarySubtitleLanguage(const QString& code) {
    saveSynced({{kSecondarySubtitleKey, codeValue(code)}});
}

void SettingsModel::setSubtitlePreferredOnly(bool on) {
    saveSynced({{u"subtitlePreferredOnly"_s, on}});
}

void SettingsModel::refreshAccount() {
    probeServer();
    allowance_.load();
}

void SettingsModel::probeServer() {
    const quint64 probe = ++probe_;
    const auto settle = [this](const QString& state, int latency) {
        if (serverState_ == state && serverLatency_ == latency) {
            return;
        }
        serverState_ = state;
        serverLatency_ = latency;
        emit serverStateChanged();
    };
    core::HaloClient* const client = data_.client();
    if (client == nullptr) {
        settle({}, 0);
        return;
    }
    // A server already known to be up stays "connected" while asked again.
    if (serverState_ != u"connected"_s) {
        settle(u"checking"_s, 0);
    }
    auto started = std::make_shared<QElapsedTimer>();
    started->start();
    static_cast<void>(client->getHealth([this, probe, started, settle](core::Result<bool> healthy) {
        if (probe != probe_) {
            return;
        }
        // Answered: a later timeout for this probe finds it moved on.
        ++probe_;
        if (healthy && *healthy) {
            settle(u"connected"_s, static_cast<int>(std::max<qint64>(1, started->elapsed())));
        } else {
            settle(u"unreachable"_s, 0);
        }
    }));
    QTimer::singleShot(kHealthTimeoutMilliseconds, this, [this, probe, settle] {
        if (probe != probe_) {
            return;
        }
        ++probe_;
        settle(u"unreachable"_s, 0);
    });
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

int SettingsModel::subtitleColor() const {
    return core::subtitleColorIndex(data_.settings.value());
}

QVariantList SettingsModel::subtitleColors() const {
    QVariantList list;
    for (const core::SubtitleColor& color : core::kSubtitleColors) {
        list.append(QVariantMap{{u"name"_s, QString::fromLatin1(color.name)},
                                {u"color"_s, QString::fromLatin1(color.hex)}});
    }
    return list;
}

bool SettingsModel::subtitleBackground() const {
    return core::subtitleBackground(data_.settings.value());
}

int SettingsModel::subtitleRaise() const {
    return core::subtitleRaise(data_.settings.value());
}

int SettingsModel::subtitleMaxRaise() const {
    return core::kMaxSubtitleRaise;
}

QVariantList SettingsModel::seekSteps() const {
    QVariantList list;
    for (const int step : core::LocalPrefs::kSeekSteps) {
        list.append(step);
    }
    return list;
}

void SettingsModel::setSubtitleColor(int index) {
    const auto at = static_cast<std::size_t>(
        std::clamp(index, 0, static_cast<int>(core::kSubtitleColors.size()) - 1));
    saveSynced({{u"subtitleColor"_s, QString::fromLatin1(core::kSubtitleColors.at(at).name)}});
}

void SettingsModel::setSubtitleBackground(bool on) {
    saveSynced({{u"subtitleBackground"_s, on}});
}

void SettingsModel::setSubtitleRaise(int percent) {
    saveSynced({{u"subtitlePositionPercent"_s, std::clamp(percent, 0, core::kMaxSubtitleRaise)}});
}

void SettingsModel::setSeekStep(int seconds) {
    prefs_.setSeekStepSeconds(seconds);
    emit changed();
}

bool SettingsModel::interfaceScaleOffered() const {
#if defined(Q_OS_LINUX)
    return true;
#else
    return false;
#endif
}

QVariantList SettingsModel::interfaceScales() const {
    QVariantList list;
    for (const int scale : core::LocalPrefs::kInterfaceScales) {
        list.append(scale);
    }
    return list;
}

void SettingsModel::setAppliedInterfaceScale(int percent) {
    appliedInterfaceScale_ = percent;
    emit changed();
}

void SettingsModel::setInterfaceScale(int percent) {
    prefs_.setInterfaceScale(percent);
    emit changed();
}

void SettingsModel::requestRestart() {
    emit restartRequested();
}

void SettingsModel::setAutoplayNextEpisode(bool on) {
    saveSynced({{kAutoplayKey, on}});
}

void SettingsModel::setHardwareDecoding(bool on) {
    prefs_.setHardwareDecoding(on);
    emit changed();
}

QStringList SettingsModel::hardwareDecodingOff() const {
    if (decoderMemory_ == nullptr || hardwareDecodingOffForAll()) {
        return {};
    }
    QStringList names;
    for (const QString& codec : decoderMemory_->blockedCodecs(QDateTime::currentMSecsSinceEpoch())) {
        names.append(codecDisplayName(codec));
    }
    names.sort(Qt::CaseInsensitive);
    return names;
}

bool SettingsModel::hardwareDecodingOffForAll() const {
    return decoderMemory_ != nullptr &&
           decoderMemory_->blockedCodecs(QDateTime::currentMSecsSinceEpoch())
               .contains(QLatin1StringView(mpv::DecoderMemory::kAnyCodec));
}

void SettingsModel::setDecoderMemory(mpv::DecoderMemory* memory) {
    if (decoderMemory_ != nullptr) {
        disconnect(decoderMemory_, nullptr, this, nullptr);
    }
    decoderMemory_ = memory;
    if (decoderMemory_ != nullptr) {
        connect(decoderMemory_, &mpv::DecoderMemory::changed, this,
                &SettingsModel::decoderMemoryChanged);
    }
    emit decoderMemoryChanged();
}

void SettingsModel::retryHardwareDecoding() {
    if (decoderMemory_ != nullptr) {
        decoderMemory_->forget();
    }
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

void SettingsModel::setQualityBadge(bool on) {
    prefs_.setQualityBadge(on);
    emit changed();
}

QStringList SettingsModel::ownUrls() const {
    // Every add-on installed for you, your copies of the ones installed for
    // everyone included: they are not in use, but they stay installed and
    // come back into use if the server's copy goes. A save that left them out
    // would uninstall them.
    QStringList urls;
    for (const core::AddonEntry& entry : data_.addons.addons().user) {
        if (entry.transportUrl.has_value()) {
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

void SettingsModel::addAddon(const QString& url) {
    // An install link (stremio://) names the same add-on over https.
    const QString trimmed = core::addons::addonLinkFromPaste(url);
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
    editOwnList(add);
}

SettingsModel::~SettingsModel() {
    // Its answer would come to a model that is gone; the serial turns it away.
    ++previewSerial_;
    if (preview_) {
        preview_->cancel();
    }
}

void SettingsModel::cancelPreview() {
    ++previewSerial_;
    if (preview_) {
        preview_->cancel();
        preview_.reset();
    }
}

void SettingsModel::previewAddon(const QString& pasted) {
    cancelPreview();
    const QString link = core::addons::addonLinkFromPaste(pasted);
    const QUrl parsed(link);
    if (!parsed.isValid() || (parsed.scheme() != u"https"_s && parsed.scheme() != u"http"_s) ||
        parsed.host().isEmpty()) {
        emit addonPreviewed({}, tr("Paste the add-on's address (it ends in manifest.json)."));
        return;
    }
    // Said now, not after the fetch: the list is already here.
    const core::AddonsResponse& installed = data_.addons.addons();
    for (const core::AddonEntry& entry : installed.global) {
        if (entry.transportUrl == link) {
            emit addonPreviewed({}, tr("This add-on is already installed for everyone."));
            return;
        }
    }
    if (ownUrls().contains(link)) {
        emit addonPreviewed({}, tr("This add-on is already installed."));
        return;
    }
    const quint64 serial = ++previewSerial_;
    const QPointer<SettingsModel> self(this);
    preview_ = resolver_.fetchManifests(
        {link}, [self, serial, link](core::Result<QList<core::addons::ResolvedManifest>> fetched) {
            if (!self || serial != self->previewSerial_) {
                return;
            }
            self->preview_.reset();
            if (!fetched.has_value()) {
                if (fetched.error().kind == core::ErrorKind::Cancelled) {
                    return;
                }
                // The resolver's sentence names the address, which can carry
                // a key: it is not repeated back.
                emit self->addonPreviewed(
                    {}, fetched.error().kind == core::ErrorKind::Network
                            ? tr("Couldn't reach this add-on. Check the address and your connection.")
                            : tr("This address doesn't lead to an add-on Halo can use."));
                return;
            }
            const QJsonObject manifest =
                fetched->isEmpty() ? QJsonObject() : fetched->first().manifest;
            QVariantMap preview{
                {u"url"_s, link},
                {u"name"_s, manifest.value(u"name"_s).toString()},
                {u"version"_s, manifest.value(u"version"_s).toString()},
                {u"logo"_s, webLogoOf(manifest)},
                {u"description"_s, manifest.value(u"description"_s).toString()}};
            insertSummary(preview, manifest);
            emit self->addonPreviewed(preview, QString());
        });
}

const core::AddonEntry* SettingsModel::ownEntry(const QString& url) const {
    for (const core::AddonEntry& entry : data_.addons.addons().user) {
        if (!entry.providedGlobally && entry.transportUrl == url) {
            return &entry;
        }
    }
    return nullptr;
}

bool SettingsModel::configureAddon(const QString& url) {
    // Your own add-ons only, and only one that names a settings page: the
    // address comes from the account, never from the page.
    const core::AddonEntry* const entry = ownEntry(url);
    if (entry == nullptr || core::defaultAddonUrls().contains(url)) {
        return false;
    }
    const QString page = core::addons::configureUrl(url, entry->manifest);
    if (page.isEmpty() || !QDesktopServices::openUrl(QUrl(page, QUrl::TolerantMode))) {
        emit actionFinished(u"addonChange"_s, tr("Halo couldn't open the add-on's settings page."));
        return false;
    }
    return true;
}

QString SettingsModel::configureSite(const QString& url) const {
    const core::AddonEntry* const entry = ownEntry(url);
    if (entry == nullptr || core::defaultAddonUrls().contains(url)) {
        return {};
    }
    const QString page = core::addons::configureUrl(url, entry->manifest);
    return page.isEmpty() ? QString() : QUrl(page, QUrl::TolerantMode).host().toLower();
}

bool SettingsModel::siteTrusted(const QString& site) const {
    return !site.isEmpty() &&
           settings_.value(u"addons/trustedSites"_s).toStringList().contains(site.toLower());
}

void SettingsModel::trustSite(const QString& site) {
    if (site.isEmpty() || siteTrusted(site)) {
        return;
    }
    QStringList sites = settings_.value(u"addons/trustedSites"_s).toStringList();
    sites.append(site.toLower());
    settings_.setValue(u"addons/trustedSites"_s, sites);
}

void SettingsModel::replaceAddon(const QString& oldUrl, const QString& pasted) {
    // Built from the list as the server has it now, as every save is. The
    // model may go before an answer arrives (the app closing).
    const QPointer<SettingsModel> self(this);
    data_.addons.refresh([self, oldUrl, pasted](core::Result<std::monostate> read) {
        if (self) {
            self->saveReplaced(oldUrl, pasted, read);
        }
    });
}

void SettingsModel::saveReplaced(const QString& oldUrl, const QString& pasted,
                                 const core::Result<std::monostate>& read) {
    if (!read.has_value()) {
        emit actionFinished(u"addonChange"_s, errorText(read.error()));
        return;
    }
    QStringList global;
    for (const core::AddonEntry& entry : data_.addons.addons().global) {
        if (entry.transportUrl.has_value()) {
            global.append(*entry.transportUrl);
        }
    }
    const QStringList current = ownUrls();
    const auto next =
        core::addons::replaceAddon(current, global, core::defaultAddonUrls(), oldUrl, pasted);
    if (!next.has_value()) {
        emit actionFinished(u"addonChange"_s, replaceRefusalText(next.error()));
        return;
    }
    if (*next == current) {
        emit actionFinished(u"addonChange"_s, QString());
        return;
    }
    const core::AddonEntry* const old = ownEntry(oldUrl);
    const bool hidden = old != nullptr && old->hideCatalogs;
    const QString link = next->at(current.indexOf(oldUrl));
    const QPointer<SettingsModel> self(this);
    data_.addons.setOwn(*next, [self, hidden, link](core::Result<std::monostate> saved) {
        if (!self) {
            return;
        }
        if (!saved.has_value()) {
            emit self->actionFinished(u"addonChange"_s, errorText(saved.error()));
            return;
        }
        self->carryCatalogsHidden(hidden, link);
    });
}

void SettingsModel::carryCatalogsHidden(bool hidden, const QString& link) {
    // The new copy is a new entry: its catalogs stay off Home if the old
    // one's were.
    const core::AddonEntry* const added = ownEntry(link);
    core::Backend* const backend = data_.backend();
    if (!hidden || added == nullptr || backend == nullptr) {
        emit actionFinished(u"addonChange"_s, QString());
        return;
    }
    const QPointer<SettingsModel> self(this);
    static_cast<void>(backend->patchAddon(added->id, true, [self](core::Result<std::monostate> patched) {
        if (!self) {
            return;
        }
        self->data_.addons.refresh();
        emit self->actionFinished(u"addonChange"_s,
                                  patched.has_value() ? QString() : errorText(patched.error()));
    }));
}

QString SettingsModel::replaceRefusalText(core::addons::ReplaceRefusal refusal) {
    switch (refusal) {
    case core::addons::ReplaceRefusal::NotALink:
        return tr("Paste the add-on's new link (it ends in manifest.json).");
    case core::addons::ReplaceRefusal::NotInList:
        return tr("This add-on is no longer in your list.");
    case core::addons::ReplaceRefusal::BuiltIn:
        return tr("Built-in add-ons stay as they are.");
    case core::addons::ReplaceRefusal::AlreadyInstalled:
        return tr("That add-on is already installed.");
    case core::addons::ReplaceRefusal::AlreadyForEveryone:
        return tr("That add-on is already installed for everyone.");
    }
    return tr("Paste the add-on's new link (it ends in manifest.json).");
}

void SettingsModel::removeAddon(const QString& url) {
    // The built-ins stay in your own list; the page offers no button for them.
    if (core::defaultAddonUrls().contains(url)) {
        return;
    }
    const auto remove = [url](const QStringList& current) {
        QStringList next = current;
        next.removeAll(url);
        return next;
    };
    editOwnList(remove);
}

void SettingsModel::setAddonOn(const QString& addonId, bool on) {
    const core::AddonsResponse& all = data_.addons.addons();
    for (const QList<core::AddonEntry>* list : {&all.global, &all.user}) {
        for (const core::AddonEntry& entry : *list) {
            if (entry.id == addonId && core::addons::isAlwaysOn(entry.manifest)) {
                emit actionFinished(u"addons"_s, tr("Halo needs this add-on, so it stays on."));
                return;
            }
        }
    }
    // Only this viewer, in their synced settings: the add-on itself is untouched.
    saveSynced({{core::addons::kDisabledAddonsKey,
                 core::addons::disabledAddonsWith(data_.settings.value(), addonId, !on)}});
}

void SettingsModel::setCatalogsHidden(const QString& addonId, bool hidden, bool global) {
    const auto done = [this](core::Result<std::monostate> answer) {
        if (!answer.has_value()) {
            emit actionFinished(u"addons"_s, errorText(answer.error()));
        }
        data_.addons.refresh();
    };
    if (global) {
        // Only this viewer's Home, in their synced settings: the add-on itself
        // is managed on the server. One it hides for everyone stays hidden.
        for (const core::AddonEntry& entry : data_.addons.addons().global) {
            if (entry.id == addonId && entry.hideCatalogs) {
                emit actionFinished(u"addons"_s, tr("The server keeps this add-on off Home for everyone."));
                return;
            }
        }
        saveSynced({{core::kHiddenGlobalCatalogsKey,
                     core::hiddenGlobalCatalogsWith(data_.settings.value(), addonId, hidden)}});
        return;
    }
    if (core::Backend* const backend = data_.backend()) {
        static_cast<void>(backend->patchAddon(addonId, hidden, done));
    }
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
