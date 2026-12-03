#pragma once

#include "models/AppData.h"
#include "mpv/MpvPlayer.h"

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

public:
    PlayerTracks(AppData& data, mpv::MpvPlayer& player, QObject* parent = nullptr);

    [[nodiscard]] QVariantList audio() const { return audio_; }
    [[nodiscard]] QVariantList subtitles() const { return subtitles_; }

    /// Chooses an audio track by mpv's id.
    Q_INVOKABLE void selectAudio(int id);
    /// Chooses a subtitle track by mpv's id; 0 turns subtitles off.
    Q_INVOKABLE void selectSubtitle(int id);

signals:
    void changed();

private:
    struct Track {
        int id = 0;
        QString type;
        QString language;
        QString title;
        bool selected = false;
    };

    void refresh();
    void applyPreferences(const QList<Track>& tracks);
    [[nodiscard]] QList<Track> read() const;

    AppData& data_;
    mpv::MpvPlayer& player_;
    QVariantList audio_;
    QVariantList subtitles_;
};

}  // namespace halo::app
