#pragma once

#include "api/Backend.h"
#include "models/AppData.h"
#include "mpv/MpvPlayer.h"
#include "subtitles/SubtitleFiles.h"
#include "subtitles/SubtitleMemory.h"
#include "sync/LocalPrefs.h"

#include <QHash>
#include <QObject>
#include <QSet>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

namespace halo::app {

/// The audio and subtitle tracks of the file that is playing, and the choice
/// between them. When a file loads, the account's preferred languages pick
/// the tracks (the audio language, and the subtitle language when one is
/// set; subtitles are otherwise off), each falling back to its second
/// language when nothing speaks the first, matching however either side
/// spells the language (`en`, `eng`, `English`). GUI thread only.
class PlayerTracks : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by the application")

    /// Each `{id, label, title, note, codec, selected}`: `label` is one line
    /// (language and name), `title` the track's own name or its language,
    /// `note` the language beside a name and the channel count, `codec` mpv's
    /// in capitals.
    Q_PROPERTY(QVariantList audio READ audio NOTIFY changed FINAL)
    /// The same for subtitles, starting with an "Off" entry (id 0); each also
    /// says whether it is one of the add-ons' (`addon`).
    Q_PROPERTY(QVariantList subtitles READ subtitles NOTIFY changed FINAL)
    /// The file's own subtitles gathered by language, in the order the menu
    /// lists them (`core::groupByLanguage`): each `{name, wanted, selected,
    /// tracks}`, `name` empty for tracks with no language tag, `wanted` when
    /// it is one of Settings' languages, `tracks` entries as in `subtitles`.
    Q_PROPERTY(QVariantList fileSubtitleGroups READ fileSubtitleGroups NOTIFY changed FINAL)
    /// The add-ons' subtitles, `{addonId, addonName, languages: [{lang,
    /// label, wanted, variants: [{id, key, selected}]}]}`: one row per
    /// language, the preferred language first then alphabetical, variants in
    /// the add-on's own order (its best guess first).
    Q_PROPERTY(QVariantList addonSubtitles READ addonSubtitles NOTIFY changed FINAL)
    /// Subtitles left out of the lists because they are in none of the
    /// languages wanted and Settings shows only those: the file's own, and
    /// the add-ons'.
    Q_PROPERTY(int hiddenFileSubtitles READ hiddenFileSubtitles NOTIFY changed FINAL)
    Q_PROPERTY(int hiddenAddonSubtitles READ hiddenAddonSubtitles NOTIFY changed FINAL)
    /// Every language is listed for this video, though Settings lists only
    /// some (`showAllSubtitleLanguages`); the next video lists as Settings says.
    Q_PROPERTY(bool showingAllLanguages READ showingAllLanguages NOTIFY changed FINAL)
    /// `none` (the video has no identity to ask about), `searching` or `done`.
    Q_PROPERTY(QString addonState READ addonState NOTIFY changed FINAL)
    /// The add-ons were asked with the file's hash, so their results match
    /// this exact file rather than its name.
    Q_PROPERTY(bool hashMatched READ hashMatched NOTIFY changed FINAL)
    /// The selected subtitle's name for the player's chip: "Off", the
    /// track's name, or an add-on subtitle's language.
    Q_PROPERTY(QString activeSubtitleLabel READ activeSubtitleLabel NOTIFY changed FINAL)
    /// mpv's codec of the selected subtitle, empty when none or not known.
    Q_PROPERTY(QString activeSubtitleCodec READ activeSubtitleCodec NOTIFY changed FINAL)
    /// The selected audio track's name, empty when there is none.
    Q_PROPERTY(QString activeAudioLabel READ activeAudioLabel NOTIFY changed FINAL)
    /// How far the subtitles are shifted, in seconds (positive shows them later).
    Q_PROPERTY(double subtitleDelay READ subtitleDelay NOTIFY delayChanged FINAL)
    /// How far the sound is shifted, in seconds (positive plays it later).
    Q_PROPERTY(double audioDelay READ audioDelay NOTIFY delayChanged FINAL)

public:
    PlayerTracks(AppData& data, mpv::MpvPlayer& player, core::SubtitleMemory& memory,
                 core::LocalPrefs& prefs, QObject* parent = nullptr);

    [[nodiscard]] QVariantList audio() const { return audio_; }
    [[nodiscard]] QVariantList subtitles() const { return subtitles_; }
    [[nodiscard]] QVariantList addonSubtitles() const { return addonSubtitles_; }
    [[nodiscard]] QVariantList fileSubtitleGroups() const { return fileSubtitleGroups_; }
    [[nodiscard]] bool showingAllLanguages() const noexcept { return showAllLanguages_; }
    [[nodiscard]] QString addonState() const { return addonState_; }
    [[nodiscard]] int hiddenFileSubtitles() const noexcept { return hiddenFileSubtitles_; }
    [[nodiscard]] int hiddenAddonSubtitles() const noexcept { return hiddenAddonSubtitles_; }
    [[nodiscard]] bool hashMatched() const noexcept { return hashMatched_; }
    [[nodiscard]] QString activeSubtitleLabel() const { return activeSubtitleLabel_; }
    [[nodiscard]] QString activeSubtitleCodec() const { return activeSubtitleCodec_; }
    [[nodiscard]] QString activeAudioLabel() const { return activeAudioLabel_; }

    [[nodiscard]] double subtitleDelay() const noexcept { return delay_; }
    [[nodiscard]] double audioDelay() const noexcept { return audioDelay_; }
    /// Shifts the subtitles by `seconds` more (negative: earlier); 0 puts them back.
    Q_INVOKABLE void nudgeSubtitleDelay(double seconds);
    /// Shifts the subtitles to `seconds`, within five seconds either way.
    Q_INVOKABLE void setSubtitleDelay(double seconds);
    /// Shifts the sound to `seconds`, within five seconds either way.
    Q_INVOKABLE void setAudioDelay(double seconds);
    /// Lists subtitles in every language for this video only.
    Q_INVOKABLE void showAllSubtitleLanguages();
    /// Chooses an audio track by mpv's id.
    Q_INVOKABLE void selectAudio(int id);
    /// Chooses a subtitle track by mpv's id; 0 turns subtitles off. Ids from
    /// `kExternalBase` up are the add-ons' subtitles, added to the file the
    /// first time they are chosen.
    Q_INVOKABLE void selectSubtitle(int id);

    /// The first id of the add-ons' subtitles in the list.
    static constexpr int kExternalBase = 100000;
    /// How long after the file opens a remembered subtitle is put back.
    static constexpr int kRestoreDelayMs = 400;

    /// Asks the add-ons for subtitles of the video that just started playing
    /// from `url`, matched by the file's hash when its host allows ranges.
    /// They join the subtitle list when they arrive, and the preferred
    /// language is applied when the file has no subtitle of its own in it.
    /// `savedSubtitle`, the subtitle saved with a download, is put on once
    /// the file is in, as the first choice: only one chosen by hand beats it.
    void loadExternal(const QString& type, const QString& videoId, const QString& url,
                      const QString& filename, const QStringList& headerLines,
                      const QString& itemId, const QString& savedSubtitle);

signals:
    void changed();
    void delayChanged();
    /// Something asked for could not be done; `text` says what, for the viewer.
    void notice(const QString& text);

private:
    /// One subtitle an add-on offers; `trackId` is mpv's id once it was added.
    /// `key` is its `core::addonSubtitleKey`, `id` the add-on's own id for it.
    struct External {
        QString key;
        QString id;
        QString url;
        QString language;
        int trackId = 0;
        QString addonId;
        QString addonName;
    };

    struct Track {
        int id = 0;
        bool external = false;
        QString type;
        QString language;
        QString title;
        QString codec;
        int channels = 0;
        bool selected = false;
    };

    void refresh();
    void applyPreferences(const QList<Track>& tracks);
    [[nodiscard]] QList<Track> read() const;

    void applyExternalPreference();
    /// Puts on the subtitle saved with a download, once its file is in.
    void addSavedSubtitle();
    /// The languages wanted, from the synced settings' first and second
    /// choice keys; empty when no first choice is set (a second alone means
    /// nothing).
    [[nodiscard]] QStringList wantedLanguages(const QString& firstKey,
                                              const QString& secondKey) const;
    [[nodiscard]] QStringList wantedSubtitleLanguages() const;
    /// Whether a subtitle in `language` is listed: always when it is
    /// selected, has no language tag, or Settings lists every language;
    /// else only in a language wanted.
    [[nodiscard]] bool subtitleListed(const QString& language, bool selected) const;
    /// Puts back what was chosen by hand for this video (or its title), when
    /// it can be found; true when one was found, so no preference overrides it.
    bool applyRemembered(bool externalsToo);
    void restoreRemembered();
    /// Records the choice for `id` as made by hand.
    void remember(int id);
    /// The choice of `id`, as the track list says it (not a hand choice yet).
    void chooseSubtitle(int id);
    void setDelay(double seconds);
    /// The add-ons' subtitles as `addonSubtitles` shows them.
    [[nodiscard]] QVariantList groupExternals(const QSet<int>& selected) const;
    /// Size, font, outline and shadow of the subtitle text, from the synced settings.
    void applyStyle();
    void addExternal(int index);

    AppData& data_;
    mpv::MpvPlayer& player_;
    core::SubtitleMemory& memory_;
    core::LocalPrefs& prefs_;
    QString videoId_;
    QString itemId_;
    /// A remembered choice was put back for the file now playing.
    bool restored_ = false;
    /// A subtitle was chosen by hand for the file now playing: no preference
    /// replaces it.
    bool handChosen_ = false;
    /// Where the subtitle picked by preference stands among the languages
    /// wanted (0 first choice, 1 second), or -1 when none was; an add-on's
    /// subtitle only replaces it with a more wanted language.
    int autoSubtitleRank_ = -1;
    bool fileReady_ = false;
    double delay_ = 0.0;
    double audioDelay_ = 0.0;
    QString addonState_ = QStringLiteral("none");
    bool hashMatched_ = false;
    QString activeSubtitleLabel_;
    QString activeSubtitleCodec_;
    QString activeAudioLabel_;
    QVariantList addonSubtitles_;
    QVariantList fileSubtitleGroups_;
    bool showAllLanguages_ = false;
    int hiddenFileSubtitles_ = 0;
    int hiddenAddonSubtitles_ = 0;
    bool restorePending_ = false;
    /// The subtitle saved with this download, and its `sub-add` while it runs.
    QString savedSubtitle_;
    quint64 savedSubtitleCommand_ = 0;
    bool externalsReady_ = false;
    QList<External> externals_;
    /// Add-on subtitles whose `sub-add` is still running, by command id.
    QHash<quint64, int> adding_;
    /// Add-on subtitles being fetched, by their add-on id.
    QSet<QString> fetching_;
    /// The add-on subtitle chosen last; one fetched after another was chosen
    /// joins the list without taking over.
    QString wantedExternal_;
    /// Fetches add-on subtitles away from mpv, which would send them the
    /// stream's headers.
    core::SubtitleFiles files_;
    quint64 generation_ = 0;
    core::Call call_;
    QVariantList audio_;
    QVariantList subtitles_;
};

}  // namespace halo::app
