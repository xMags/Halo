#include "models/PlayerTracks.h"

#include "subtitles/Languages.h"

namespace halo::app {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

QString labelOf(const QString& language, const QString& title, int id) {
    QString label =
        language.isEmpty() ? QObject::tr("Track %1").arg(id) : core::languageLabel(language);
    if (!title.isEmpty() && title.compare(label, Qt::CaseInsensitive) != 0) {
        label += u" · "_s + title;
    }
    return label;
}

}  // namespace

PlayerTracks::PlayerTracks(AppData& data, mpv::MpvPlayer& player, QObject* parent)
    : QObject(parent), data_(data), player_(player) {
    connect(&player_, &mpv::MpvPlayer::fileLoaded, this, [this] {
        applyPreferences(read());
        refresh();
    });
}

QList<PlayerTracks::Track> PlayerTracks::read() const {
    QList<Track> tracks;
    const int count = player_.propertyString("track-list/count").toInt();
    for (int index = 0; index < count; ++index) {
        const QByteArray base = "track-list/" + QByteArray::number(index) + "/";
        Track track;
        track.type = player_.propertyString(base + "type");
        track.id = player_.propertyString(base + "id").toInt();
        track.language = player_.propertyString(base + "lang");
        track.title = player_.propertyString(base + "title");
        track.selected = player_.propertyString(base + "selected") == u"yes"_s;
        if (track.type == u"audio"_s || track.type == u"sub"_s) {
            tracks.append(track);
        }
    }
    return tracks;
}

void PlayerTracks::applyPreferences(const QList<Track>& tracks) {
    const QJsonObject settings = data_.settings.value();
    const QString audioLanguage = settings.value(u"preferredAudioLang"_s).toString();
    const QString subtitleLanguage = settings.value(u"preferredSubtitleLang"_s).toString();
    if (!audioLanguage.isEmpty()) {
        for (const Track& track : tracks) {
            if (track.type == u"audio"_s && !track.language.isEmpty() &&
                core::languageMatches(track.language, audioLanguage)) {
                selectAudio(track.id);
                break;
            }
        }
    }
    // Subtitles are off unless a language is preferred and a track speaks it.
    int subtitle = 0;
    if (!subtitleLanguage.isEmpty()) {
        for (const Track& track : tracks) {
            if (track.type == u"sub"_s && !track.language.isEmpty() &&
                core::languageMatches(track.language, subtitleLanguage)) {
                subtitle = track.id;
                break;
            }
        }
    }
    selectSubtitle(subtitle);
}

void PlayerTracks::refresh() {
    audio_.clear();
    subtitles_.clear();
    subtitles_.append(QVariantMap{{u"id"_s, 0}, {u"label"_s, tr("Off")}, {u"selected"_s, true}});
    for (const Track& track : read()) {
        const QVariantMap entry{{u"id"_s, track.id},
                                {u"label"_s, labelOf(track.language, track.title, track.id)},
                                {u"selected"_s, track.selected}};
        if (track.type == u"audio"_s) {
            audio_.append(entry);
        } else {
            if (track.selected) {
                QVariantMap off = subtitles_.first().toMap();
                off.insert(u"selected"_s, false);
                subtitles_[0] = off;
            }
            subtitles_.append(entry);
        }
    }
    emit changed();
}

void PlayerTracks::selectAudio(int id) {
    static_cast<void>(player_.setPropertyString("aid", QByteArray::number(id)));
    refresh();
}

void PlayerTracks::selectSubtitle(int id) {
    const QByteArray value = id == 0 ? QByteArrayLiteral("no") : QByteArray::number(id);
    static_cast<void>(player_.setPropertyString("sid", value));
    refresh();
}

}  // namespace halo::app
