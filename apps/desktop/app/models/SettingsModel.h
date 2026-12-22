#pragma once

#include "addons/AddonList.h"
#include "addons/AddonResolver.h"
#include "async/Reply.h"
#include "api/Types.h"
#include "auth/AppSession.h"
#include "downloads/DownloadService.h"
#include "models/AllowanceModel.h"
#include "models/AppData.h"
#include "mpv/DecoderMemory.h"
#include "sync/LocalPrefs.h"

#include <QObject>
#include <QSettings>
#include <QStringList>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <functional>
#include <memory>

namespace halo::app {

/// What the Settings page reads and changes: the account's synced
/// preferences (kept on the server, last write wins), this machine's own
/// preferences, and the add-on list. The page only draws and forwards; the
/// rules live here and in `core`. GUI thread only.
class SettingsModel : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by the application")

    /// The account's counter of plays, asked for each time the page opens.
    Q_PROPERTY(halo::app::AllowanceModel* allowance READ allowance CONSTANT FINAL)
    /// The synced settings have been read (server or mirror); changes are
    /// refused before that, as a patch on nothing would wipe the rest.
    Q_PROPERTY(bool ready READ ready NOTIFY changed FINAL)
    Q_PROPERTY(QString audioLanguage READ audioLanguage NOTIFY changed FINAL)
    Q_PROPERTY(QString subtitleLanguage READ subtitleLanguage NOTIFY changed FINAL)
    /// Used when nothing speaks the language above; empty for none.
    Q_PROPERTY(QString secondaryAudioLanguage READ secondaryAudioLanguage NOTIFY changed FINAL)
    Q_PROPERTY(QString secondarySubtitleLanguage READ secondarySubtitleLanguage NOTIFY changed FINAL)
    /// The player lists add-on subtitles in those two languages only.
    Q_PROPERTY(bool subtitlePreferredOnly READ subtitlePreferredOnly NOTIFY changed FINAL)
    /// The language Home's language rows (such as TMDB's) are asked in, and
    /// what the first such row offers; empty when no add-on has one.
    Q_PROPERTY(QString catalogLanguage READ catalogLanguage NOTIFY changed FINAL)
    Q_PROPERTY(QStringList catalogLanguages READ catalogLanguages NOTIFY addonsChanged FINAL)
    Q_PROPERTY(bool autoplayNextEpisode READ autoplayNextEpisode NOTIFY changed FINAL)
    /// Subtitle look, synced: font family ("" is the default), size in
    /// percent, outline step 0 to 3 (none, thin, normal, thick) and shadow.
    Q_PROPERTY(QString subtitleFont READ subtitleFont NOTIFY changed FINAL)
    Q_PROPERTY(int subtitleScale READ subtitleScale NOTIFY changed FINAL)
    Q_PROPERTY(int subtitleOutline READ subtitleOutline NOTIFY changed FINAL)
    Q_PROPERTY(bool subtitleShadow READ subtitleShadow NOTIFY changed FINAL)
    /// Text colour as an index into `subtitleColors` (`{name, color}`), a dark
    /// box behind the text, and how far the line is raised (0 to
    /// `subtitleMaxRaise` percent of the picture's height).
    Q_PROPERTY(int subtitleColor READ subtitleColor NOTIFY changed FINAL)
    Q_PROPERTY(QVariantList subtitleColors READ subtitleColors CONSTANT FINAL)
    Q_PROPERTY(bool subtitleBackground READ subtitleBackground NOTIFY changed FINAL)
    Q_PROPERTY(int subtitleRaise READ subtitleRaise NOTIFY changed FINAL)
    Q_PROPERTY(int subtitleMaxRaise READ subtitleMaxRaise CONSTANT FINAL)
    /// How far the player's arrow keys skip, in seconds (this machine only),
    /// and the steps offered.
    Q_PROPERTY(int seekStep READ seekStep NOTIFY changed FINAL)
    Q_PROPERTY(QVariantList seekSteps READ seekSteps CONSTANT FINAL)
    /// The interface's size can be chosen here (Linux: elsewhere the system's
    /// display scale is the one to use).
    Q_PROPERTY(bool interfaceScaleOffered READ interfaceScaleOffered CONSTANT FINAL)
    /// The chosen size, in percent; it takes effect at the next start.
    Q_PROPERTY(int interfaceScale READ interfaceScale NOTIFY changed FINAL)
    Q_PROPERTY(QVariantList interfaceScales READ interfaceScales CONSTANT FINAL)
    /// The chosen size is not the one this run started with.
    Q_PROPERTY(bool interfaceScalePending READ interfaceScalePending NOTIFY changed FINAL)
    Q_PROPERTY(bool hardwareDecoding READ hardwareDecoding NOTIFY changed FINAL)
    /// The codecs whose hardware decoder failed on this machine and now decode
    /// in software, by their usual names ("HEVC"), sorted; empty when none.
    Q_PROPERTY(QStringList hardwareDecodingOff READ hardwareDecodingOff NOTIFY decoderMemoryChanged FINAL)
    /// Every codec does (the decoder failed before its codec was known).
    Q_PROPERTY(bool hardwareDecodingOffForAll READ hardwareDecodingOffForAll NOTIFY decoderMemoryChanged FINAL)
    /// A styled subtitle track keeps its own fonts and positions (this machine only).
    Q_PROPERTY(bool subtitleTrackStyling READ subtitleTrackStyling NOTIFY changed FINAL)
    Q_PROPERTY(bool discordPresence READ discordPresence NOTIFY changed FINAL)
    Q_PROPERTY(bool resumePlayback READ resumePlayback NOTIFY changed FINAL)
    Q_PROPERTY(bool qualityBadge READ qualityBadge NOTIFY changed FINAL)
    /// `{code, label}` for the language pickers, with "none" first.
    Q_PROPERTY(QVariantList languages READ languages CONSTANT FINAL)
    /// The account's add-ons, those for everyone first: `{id, name, url,
    /// version, description, hidden, homeSwitchable, turnedOff, canTurnOff,
    /// logo, global, shadowed, shadowedNote, builtIn, hasCatalogs}`; `logo` is a web
    /// address or empty. `turnedOff`: the viewer turned it off, so Halo does
    /// not use it for them; `canTurnOff`: it has that switch (not Cinemeta or
    /// OpenSubtitles, which Halo needs). `hidden`:
    /// its catalogs are off Home, by its entry or, on one for everyone, by
    /// the viewer. `homeSwitchable`: the viewer can move that switch.
    /// `shadowed`: one of your own the server skips, as it is also installed
    /// for everyone, or, without an account, one another installed add-on
    /// provides; `shadowedNote` says which, empty when not shadowed.
    /// `builtIn`: one of your own every account carries, which cannot be
    /// removed.
    Q_PROPERTY(QVariantList addons READ addons NOTIFY addonsChanged FINAL)
    Q_PROPERTY(QString downloadFolder READ downloadFolder NOTIFY downloadFolderChanged FINAL)
    /// The same folder as a file address, for a folder picker to start in.
    Q_PROPERTY(QUrl downloadFolderUrl READ downloadFolderUrl NOTIFY downloadFolderChanged FINAL)
    Q_PROPERTY(QString version READ version CONSTANT FINAL)
    Q_PROPERTY(QString serverUrl READ serverUrl NOTIFY changed FINAL)
    /// The server's status from the last `probeServer()`: `checking`,
    /// `connected` or `unreachable`; empty without an account.
    Q_PROPERTY(QString serverState READ serverState NOTIFY serverStateChanged FINAL)
    /// How long the server took to answer, in ms, once `connected`.
    Q_PROPERTY(int serverLatency READ serverLatency NOTIFY serverStateChanged FINAL)

public:
    static constexpr int kHealthTimeoutMilliseconds = 6000;

    /// `data`, `prefs`, `engine` and `settings` outlive this; `transport`
    /// fetches an add-on's manifest for `previewAddon`.
    SettingsModel(AppData& data, AppSession& session, core::LocalPrefs& prefs,
                  core::downloads::DownloadService& engine, QSettings& settings,
                  std::shared_ptr<core::HttpTransport> transport, QObject* parent = nullptr);
    ~SettingsModel() override;

    [[nodiscard]] bool ready() const;
    [[nodiscard]] QString audioLanguage() const;
    [[nodiscard]] QString subtitleLanguage() const;
    [[nodiscard]] QString secondaryAudioLanguage() const;
    [[nodiscard]] QString secondarySubtitleLanguage() const;
    [[nodiscard]] bool subtitlePreferredOnly() const;
    [[nodiscard]] QString catalogLanguage() const;
    [[nodiscard]] QStringList catalogLanguages() const;
    [[nodiscard]] bool autoplayNextEpisode() const;
    [[nodiscard]] QString subtitleFont() const;
    [[nodiscard]] int subtitleScale() const;
    [[nodiscard]] int subtitleOutline() const;
    [[nodiscard]] bool subtitleShadow() const;
    [[nodiscard]] int subtitleColor() const;
    [[nodiscard]] QVariantList subtitleColors() const;
    [[nodiscard]] bool subtitleBackground() const;
    [[nodiscard]] int subtitleRaise() const;
    [[nodiscard]] int subtitleMaxRaise() const;
    [[nodiscard]] int seekStep() const { return prefs_.seekStepSeconds(); }
    [[nodiscard]] QVariantList seekSteps() const;
    [[nodiscard]] bool interfaceScaleOffered() const;
    [[nodiscard]] int interfaceScale() const { return prefs_.interfaceScale(); }
    [[nodiscard]] QVariantList interfaceScales() const;
    [[nodiscard]] bool interfaceScalePending() const {
        return prefs_.interfaceScale() != appliedInterfaceScale_;
    }
    /// The size this run started with, in percent; until it is set, the
    /// chosen one (nothing pending).
    void setAppliedInterfaceScale(int percent);
    [[nodiscard]] bool hardwareDecoding() const { return prefs_.hardwareDecoding(); }
    [[nodiscard]] QStringList hardwareDecodingOff() const;
    [[nodiscard]] bool hardwareDecodingOffForAll() const;
    /// The player's record of failed hardware decoders, which `memory`
    /// outlives; until it is set, nothing is reported as off.
    void setDecoderMemory(mpv::DecoderMemory* memory);
    [[nodiscard]] bool subtitleTrackStyling() const { return prefs_.subtitleTrackStyling(); }
    [[nodiscard]] bool discordPresence() const { return prefs_.discordPresence(); }
    [[nodiscard]] bool resumePlayback() const { return prefs_.resumePlayback(); }
    [[nodiscard]] bool qualityBadge() const { return prefs_.qualityBadge(); }
    [[nodiscard]] QVariantList languages() const;
    [[nodiscard]] QVariantList addons() const;
    [[nodiscard]] QString downloadFolder() const { return engine_.downloadRoot(); }
    /// Made by `QUrl` rather than by joining strings, so a path that starts
    /// with a slash or holds `#` or `%` stays the same folder.
    [[nodiscard]] QUrl downloadFolderUrl() const { return QUrl::fromLocalFile(downloadFolder()); }
    [[nodiscard]] QString version() const;
    [[nodiscard]] QString serverUrl() const;
    [[nodiscard]] AllowanceModel* allowance() noexcept { return &allowance_; }
    [[nodiscard]] QString serverState() const { return serverState_; }
    [[nodiscard]] int serverLatency() const noexcept { return serverLatency_; }

    /// What the account's rows show, asked again: the server's status and
    /// the counter of plays.
    Q_INVOKABLE void refreshAccount();
    /// Asks the server whether it is up, and times the answer. One already
    /// connected stays so while it is asked again. Gives up after
    /// `kHealthTimeoutMilliseconds`.
    Q_INVOKABLE void probeServer();

    /// An empty code clears the preference.
    Q_INVOKABLE void setAudioLanguage(const QString& code);
    Q_INVOKABLE void setSubtitleLanguage(const QString& code);
    Q_INVOKABLE void setSecondaryAudioLanguage(const QString& code);
    Q_INVOKABLE void setSecondarySubtitleLanguage(const QString& code);
    Q_INVOKABLE void setSubtitlePreferredOnly(bool on);
    Q_INVOKABLE void setAutoplayNextEpisode(bool on);
    /// An empty name clears it: the add-on's own default.
    Q_INVOKABLE void setCatalogLanguage(const QString& language);
    Q_INVOKABLE void setSubtitleFont(const QString& family);
    Q_INVOKABLE void setSubtitleScale(int percent);
    Q_INVOKABLE void setSubtitleOutline(int step);
    Q_INVOKABLE void setSubtitleShadow(bool on);
    /// An index into `subtitleColors`.
    Q_INVOKABLE void setSubtitleColor(int index);
    Q_INVOKABLE void setSubtitleBackground(bool on);
    Q_INVOKABLE void setSubtitleRaise(int percent);
    Q_INVOKABLE void setSeekStep(int seconds);
    /// One of `interfaceScales`.
    Q_INVOKABLE void setInterfaceScale(int percent);
    /// Asks to start Halo again, to apply what only applies at start-up.
    Q_INVOKABLE void requestRestart();
    Q_INVOKABLE void setHardwareDecoding(bool on);
    /// Lets every codec try its hardware decoder again from the next video.
    Q_INVOKABLE void retryHardwareDecoding();
    Q_INVOKABLE void setSubtitleTrackStyling(bool on);
    Q_INVOKABLE void setResumePlayback(bool on);
    Q_INVOKABLE void setQualityBadge(bool on);
    Q_INVOKABLE void setDiscordPresence(bool on);

    /// Adds an add-on by its manifest address, at the end of the account's
    /// own list as the server has it now (another device may have changed it).
    /// The answer comes through `actionFinished`.
    Q_INVOKABLE void addAddon(const QString& url);
    /// Reads the add-on at a pasted address (an https address or an install
    /// link) without installing it, so the person sees what it adds first.
    /// The answer comes through `addonPreviewed`; a newer preview, or
    /// `cancelPreview`, calls off an older one, which then never answers.
    Q_INVOKABLE void previewAddon(const QString& pasted);
    Q_INVOKABLE void cancelPreview();
    /// Uninstalls one of your own; those for everyone are managed on the server.
    Q_INVOKABLE void removeAddon(const QString& url);
    /// Opens one of your own add-ons' settings page in the browser; false
    /// when it has none or it could not be opened (said through
    /// `actionFinished("addonChange", ...)`).
    Q_INVOKABLE bool configureAddon(const QString& url);
    /// The site an own add-on's settings page is on ("acmelibrary.example"),
    /// to name before leaving Halo for it; empty when it has none. Never the
    /// whole address: it often carries a key.
    [[nodiscard]] Q_INVOKABLE QString configureSite(const QString& url) const;
    /// Whether leaving for this site was trusted with "don't ask again".
    [[nodiscard]] Q_INVOKABLE bool siteTrusted(const QString& site) const;
    Q_INVOKABLE void trustSite(const QString& site);
    /// Puts the pasted link (an https address or an install link) in place of
    /// one of your own add-ons, keeping its position and whether its catalogs
    /// show on Home. The answer comes through `actionFinished("addonChange", ...)`.
    Q_INVOKABLE void replaceAddon(const QString& oldUrl, const QString& pasted);
    /// Shows or hides an add-on's catalogs on Home: on your own, its entry's
    /// setting; on one for everyone (`global`), only your Home, kept in your
    /// synced settings.
    Q_INVOKABLE void setCatalogsHidden(const QString& addonId, bool hidden, bool global);
    /// Turns an add-on off for this viewer, or back on, on every device and
    /// for them only, kept in their synced settings. Cinemeta and
    /// OpenSubtitles stay on.
    Q_INVOKABLE void setAddonOn(const QString& addonId, bool on);
    Q_INVOKABLE void openDownloadFolder() const;
    /// New downloads go to this folder; the ones already saved stay where
    /// they are. The answer comes through `actionFinished("downloads", ...)`.
    Q_INVOKABLE void setDownloadFolder(const QUrl& folder);

signals:
    void changed();
    void addonsChanged();
    void serverStateChanged();
    void downloadFolderChanged();
    void decoderMemoryChanged();
    /// `requestRestart`: the app's owner relaunches it.
    void restartRequested();
    /// A change was refused or failed; the message says why. Empty on success.
    void actionFinished(const QString& what, const QString& error);
    /// `previewAddon`'s answer: `{url, name, version, logo, description,
    /// kinds, forLine, catalogNames, catalogCount}`, or an empty map and why.
    void addonPreviewed(const QVariantMap& preview, const QString& error);

private:
    void saveSynced(const QJsonObject& patch);
    /// Reads the add-on list again, then applies `edit` to the account's own URLs.
    void editOwnList(const std::function<QStringList(const QStringList&)>& edit);
    [[nodiscard]] QStringList ownUrls() const;
    /// Your own add-on at `url` in use (not shadowed by a global copy), or null.
    [[nodiscard]] const core::AddonEntry* ownEntry(const QString& url) const;
    [[nodiscard]] static QString replaceRefusalText(core::addons::ReplaceRefusal refusal);
    /// `replaceAddon` once the list has been read again.
    void saveReplaced(const QString& oldUrl, const QString& pasted,
                      const core::Result<std::monostate>& read);
    /// After a change is saved: hides the new copy's catalogs when the old
    /// one's were, then answers.
    void carryCatalogsHidden(bool hidden, const QString& link);

    AppData& data_;
    AppSession& session_;
    core::LocalPrefs& prefs_;
    mpv::DecoderMemory* decoderMemory_ = nullptr;
    int appliedInterfaceScale_;
    core::downloads::DownloadService& engine_;
    QSettings& settings_;
    AllowanceModel allowance_;
    QString serverState_;
    int serverLatency_ = 0;
    /// Bumped by every probe, so only the newest one's answer counts.
    quint64 probe_ = 0;
    core::addons::AddonResolver resolver_;
    /// The preview in flight; bumped with every one, so only the newest
    /// one's answer counts.
    core::Call preview_;
    quint64 previewSerial_ = 0;
};

}  // namespace halo::app
