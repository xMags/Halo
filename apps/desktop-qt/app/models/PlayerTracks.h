#pragma once

#include "api/HaloClient.h"
#include "models/AppData.h"
#include "mpv/MpvPlayer.h"
#include "subtitles/SubtitleMemory.h"

#include <QHash>
#include <QObject>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

namespace halo::app {

/// The audio and subtitle tracks of the file that is playing, and the choice
/// between them. When a file loads, the account's preferred languages pick
/// the tracks (the audio language, and the subtitle language when one is
/// set; subtitles are otherwise off), matching however either side spells the
/// language (`en`, `eng`, `English`). GUI thread only.
class PlayerTracks : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by the application")

    /// Each `{id, label, selected}`; subtitles start with an "Off" entry (id 0).
    Q_PROPERTY(QVariantList audio READ audio NOTIFY changed FINAL)
    Q_PROPERTY(QVariantList subtitles READ subtitles NOTIFY changed FINAL)
    /// How far the subtitles are shifted, in seconds (positive shows them later).
    Q_PROPERTY(double subtitleDelay READ subtitleDelay NOTIFY delayChanged FINAL)

public:
    PlayerTracks(AppData& data, mpv::MpvPlayer& player, core::SubtitleMemory& memory,
                 QObject* parent = nullptr);

    [[nodiscard]] QVariantList audio() const { return audio_; }
    [[nodiscard]] QVariantList subtitles() const { return subtitles_; }

    /// Chooses an audio track by mpv's id.
    [[nodiscard]] double subtitleDelay() const noexcept { return delay_; }
    /// Shifts the subtitles by `seconds` more (negative: earlier); 0 puts them back.
    Q_INVOKABLE void nudgeSubtitleDelay(double seconds);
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
    void loadExternal(const QString& type, const QString& videoId, const QString& url,
                      const QString& filename, const QStringList& headerLines,
                      const QString& itemId);

signals:
    void changed();
    void delayChanged();

private:
    /// One subtitle an add-on offers; `trackId` is mpv's id once it was added.
    struct External {
        QString key;
        QString url;
        QString language;
        int trackId = 0;
    };

    struct Track {
        int id = 0;
        bool external = false;
        QString type;
        QString language;
        QString title;
        bool selected = false;
    };

    void refresh();
    void applyPreferences(const QList<Track>& tracks);
    [[nodiscard]] QList<Track> read() const;

    void applyExternalPreference();
    /// Puts back what was chosen by hand for this video (or its title), when
    /// it can be found; true when one was found, so no preference overrides it.
    bool applyRemembered(bool externalsToo);
    void restoreRemembered();
    /// Records the choice for `id` as made by hand.
    void remember(int id);
    /// The choice of `id`, as the track list says it (not a hand choice yet).
    void chooseSubtitle(int id);
    void setDelay(double seconds);
    /// Size, font, outline and shadow of the subtitle text, from the synced settings.
    void applyStyle();
    void addExternal(int index);

    AppData& data_;
    mpv::MpvPlayer& player_;
    core::SubtitleMemory& memory_;
    QString videoId_;
    QString itemId_;
    /// A remembered choice was put back for the file now playing.
    bool restored_ = false;
    bool fileReady_ = false;
    double delay_ = 0.0;
    bool restorePending_ = false;
    bool externalsReady_ = false;
    QList<External> externals_;
    /// Add-on subtitles whose `sub-add` is still running, by command id.
    QHash<quint64, int> adding_;
    quint64 generation_ = 0;
    core::Call call_;
    QVariantList audio_;
    QVariantList subtitles_;
};

}  // namespace halo::app
