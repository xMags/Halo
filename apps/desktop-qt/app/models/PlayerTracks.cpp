#include "models/PlayerTracks.h"

#include "rules/RequestHeaders.h"
#include "subtitles/Languages.h"
#include "subtitles/VideoHash.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QSet>
#include <QTimer>

#include <algorithm>
#include <cmath>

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

PlayerTracks::PlayerTracks(AppData& data, mpv::MpvPlayer& player, core::SubtitleMemory& memory,
                           QObject* parent)
    : QObject(parent), data_(data), player_(player), memory_(memory) {
    connect(&player_, &mpv::MpvPlayer::fileLoaded, this, [this] {
        fileReady_ = true;
        // The delay belongs to one file.
        setDelay(0.0);
        applyPreferences(read());
        refresh();
        restoreRemembered();
        applyExternalPreference();
        applyStyle();
    });
    // A change in Settings shows on the playing file at once.
    connect(&data_.settings, &core::SyncedSettings::changed, this, [this] { applyStyle(); });
    connect(&player_, &mpv::MpvPlayer::commandFinished, this, [this](quint64 id, int status) {
        const auto found = adding_.constFind(id);
        if (found == adding_.constEnd()) {
            return;
        }
        const int index = found.value();
        adding_.remove(id);
        if (status < 0 && index >= 0 && index < externals_.size()) {
            externals_[index].trackId = 0;
        }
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
        track.external = player_.propertyString(base + "external") == u"yes"_s;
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
    // An app default, not a choice: it must not be remembered.
    chooseSubtitle(subtitle);
}

void PlayerTracks::refresh() {
    audio_.clear();
    subtitles_.clear();
    subtitles_.append(QVariantMap{{u"id"_s, 0}, {u"label"_s, tr("Off")}, {u"selected"_s, true}});
    QSet<int> selectedExternals;
    for (External& external : externals_) {
        external.trackId = 0;
    }
    const QList<Track> tracks = read();
    for (const Track& track : tracks) {
        if (track.type != u"sub"_s || !track.external) {
            continue;
        }
        // An add-on's subtitle once added: its track carries the add-on's id as its title.
        for (qsizetype index = 0; index < externals_.size(); ++index) {
            if (externals_.at(index).key == track.title) {
                externals_[index].trackId = track.id;
                if (track.selected) {
                    selectedExternals.insert(static_cast<int>(index));
                }
            }
        }
    }
    const auto turnOff = [this] {
        QVariantMap off = subtitles_.first().toMap();
        off.insert(u"selected"_s, false);
        subtitles_[0] = off;
    };
    for (const Track& track : tracks) {
        const bool addonTrack =
            track.external && std::ranges::any_of(externals_, [&track](const External& e) {
                return e.key == track.title;
            });
        if (addonTrack) {
            continue;
        }
        const QVariantMap entry{{u"id"_s, track.id},
                                {u"label"_s, labelOf(track.language, track.title, track.id)},
                                {u"selected"_s, track.selected}};
        if (track.type == u"audio"_s) {
            audio_.append(entry);
        } else {
            if (track.selected) {
                turnOff();
            }
            subtitles_.append(entry);
        }
    }
    for (qsizetype index = 0; index < externals_.size(); ++index) {
        const External& external = externals_.at(index);
        const bool selected = selectedExternals.contains(static_cast<int>(index));
        if (selected) {
            turnOff();
        }
        subtitles_.append(QVariantMap{
            {u"id"_s, kExternalBase + static_cast<int>(index)},
            {u"label"_s, core::languageLabel(external.language) + u" \u00B7 "_s + tr("add-on")},
            {u"selected"_s, selected}});
    }
    emit changed();
}

void PlayerTracks::selectAudio(int id) {
    static_cast<void>(player_.setPropertyString("aid", QByteArray::number(id)));
    refresh();
}

void PlayerTracks::addExternal(int index) {
    const External& external = externals_.at(index);
    // `sub-add` makes a new track every call, so it runs once per subtitle;
    // later choices switch to the track it made. The add-on's id rides in the
    // track title: its URLs change on every fetch, so they are no identity.
    const quint64 id = player_.commandAsync(
        {u"sub-add"_s, external.url, u"select"_s, external.key, external.language});
    if (id != 0) {
        adding_.insert(id, index);
    }
}

void PlayerTracks::setDelay(double seconds) {
    const double rounded = std::round(std::clamp(seconds, -30.0, 30.0) * 10.0) / 10.0;
    static_cast<void>(player_.setPropertyString("sub-delay", QByteArray::number(rounded, 'f', 1)));
    if (delay_ != rounded) {
        delay_ = rounded;
        emit delayChanged();
    }
}

void PlayerTracks::nudgeSubtitleDelay(double seconds) {
    setDelay(seconds == 0.0 ? 0.0 : delay_ + seconds);
}

void PlayerTracks::selectSubtitle(int id) {
    // Only a choice made by hand is remembered.
    remember(id);
    chooseSubtitle(id);
}

void PlayerTracks::remember(int id) {
    core::SubtitleChoice choice;
    if (id == 0) {
        choice.kind = core::SubtitleChoice::Kind::Off;
    } else if (id >= kExternalBase) {
        const int index = id - kExternalBase;
        if (index < 0 || index >= externals_.size()) {
            return;
        }
        choice.kind = core::SubtitleChoice::Kind::External;
        choice.language = externals_.at(index).language;
        choice.subtitleId = externals_.at(index).key;
    } else {
        choice.kind = core::SubtitleChoice::Kind::Embedded;
        for (const Track& track : read()) {
            if (track.type == u"sub"_s && track.id == id) {
                choice.language = track.language;
                choice.trackName = track.title;
            }
        }
    }
    memory_.remember(videoId_, itemId_, choice);
}

void PlayerTracks::restoreRemembered() {
    // The file's own tracks and the add-ons' subtitles arrive in either order;
    // the choice is put back once what it names can be found. Not in the same
    // breath as the file opening: mpv picks its own default track just after,
    // and would take the choice back.
    if (restored_ || !fileReady_ || restorePending_) {
        return;
    }
    restorePending_ = true;
    const quint64 generation = generation_;
    QTimer::singleShot(kRestoreDelayMs, this, [this, generation] {
        restorePending_ = false;
        if (generation != generation_ || restored_) {
            return;
        }
        restored_ = applyRemembered(externalsReady_);
    });
}

bool PlayerTracks::applyRemembered(bool externalsToo) {
    const auto choice = memory_.choice(videoId_, itemId_);
    if (!choice.has_value()) {
        return false;
    }
    using Kind = core::SubtitleChoice::Kind;
    if (choice->kind == Kind::Off) {
        chooseSubtitle(0);
        return true;
    }
    if (choice->kind == Kind::Embedded) {
        // The same track by name first, then any in that language.
        int byLanguage = 0;
        for (const Track& track : read()) {
            if (track.type != u"sub"_s || track.external) {
                continue;
            }
            if (!choice->trackName.isEmpty() && track.title == choice->trackName) {
                chooseSubtitle(track.id);
                return true;
            }
            if (byLanguage == 0 && !choice->language.isEmpty() &&
                core::languageMatches(track.language, choice->language)) {
                byLanguage = track.id;
            }
        }
        if (byLanguage != 0) {
            chooseSubtitle(byLanguage);
            return true;
        }
        return false;
    }
    if (!externalsToo) {
        return false;
    }
    for (qsizetype index = 0; index < externals_.size(); ++index) {
        if (!choice->subtitleId.isEmpty() && externals_.at(index).key == choice->subtitleId) {
            chooseSubtitle(kExternalBase + static_cast<int>(index));
            return true;
        }
    }
    for (qsizetype index = 0; index < externals_.size(); ++index) {
        if (core::languageMatches(externals_.at(index).language, choice->language)) {
            chooseSubtitle(kExternalBase + static_cast<int>(index));
            return true;
        }
    }
    return false;
}

void PlayerTracks::chooseSubtitle(int id) {
    if (id >= kExternalBase) {
        const int index = id - kExternalBase;
        if (index < 0 || index >= externals_.size()) {
            return;
        }
        if (externals_.at(index).trackId != 0) {
            static_cast<void>(
                player_.setPropertyString("sid", QByteArray::number(externals_.at(index).trackId)));
            refresh();
        } else if (!adding_.values().contains(index)) {
            addExternal(index);
        }
        return;
    }
    const QByteArray value = id == 0 ? QByteArrayLiteral("no") : QByteArray::number(id);
    static_cast<void>(player_.setPropertyString("sid", value));
    refresh();
}

void PlayerTracks::loadExternal(const QString& type, const QString& videoId, const QString& url,
                                const QString& filename, const QStringList& headerLines,
                                const QString& itemId) {
    ++generation_;
    videoId_ = videoId;
    itemId_ = itemId;
    // What the file and the add-ons have said so far belongs to the last video.
    fileReady_ = false;
    externalsReady_ = false;
    restored_ = false;
    if (call_) {
        call_->cancel();
        call_.reset();
    }
    externals_.clear();
    adding_.clear();
    core::HaloClient* const client = data_.client();
    const std::shared_ptr<core::HttpTransport> transport = data_.session().transport();
    if (client == nullptr || type.isEmpty() || videoId.isEmpty()) {
        refresh();
        return;
    }
    const quint64 generation = generation_;
    const auto ask = [this, generation, type, videoId](core::SubtitleQuery query) {
        core::HaloClient* const current = data_.client();
        if (generation != generation_ || current == nullptr) {
            return;
        }
        call_ = current->getSubtitles(
            type, videoId, query, [this, generation](core::Result<QJsonObject> answer) {
                if (generation != generation_ || !answer.has_value()) {
                    return;
                }
                externals_.clear();
                // One group of subtitles per add-on that answered.
                for (const QJsonValue& group : answer->value(u"results"_s).toArray()) {
                    for (const QJsonValue& value :
                         group.toObject().value(u"subtitles"_s).toArray()) {
                        const QJsonObject row = value.toObject();
                        const QString url = row.value(u"url"_s).toString();
                        if (url.isEmpty()) {
                            continue;
                        }
                        externals_.append(External{row.value(u"id"_s).toVariant().toString(), url,
                                                   row.value(u"lang"_s).toString(), 0});
                    }
                }
                externalsReady_ = true;
                refresh();
                restoreRemembered();
                applyExternalPreference();
            });
    };
    core::SubtitleQuery base;
    base.filename = filename;
    // The file's hash makes the match exact; a host that refuses ranges, or a
    // local file, is asked about by name only.
    const bool remote = url.startsWith(u"http://"_s) || url.startsWith(u"https://"_s);
    if (!remote || !transport) {
        ask(base);
        return;
    }
    call_ = core::computeVideoHash(
        *transport, url,
        [ask, base](core::Result<core::VideoHash> hashed) mutable {
            if (hashed.has_value()) {
                base.videoHash = hashed->hash;
                base.videoSize = hashed->size;
            }
            ask(base);
        },
        core::headersFromLines(headerLines));
}

void PlayerTracks::applyExternalPreference() {
    // Only when the file has no subtitle of its own in the language wanted,
    // and nothing is showing yet.
    const QString wanted = data_.settings.value().value(u"preferredSubtitleLang"_s).toString();
    if (restored_ || wanted.isEmpty() || externals_.isEmpty()) {
        return;
    }
    for (const QVariant& entry : subtitles_) {
        if (entry.toMap().value(u"selected"_s).toBool() &&
            entry.toMap().value(u"id"_s).toInt() != 0) {
            return;
        }
    }
    for (qsizetype index = 0; index < externals_.size(); ++index) {
        if (core::languageMatches(externals_.at(index).language, wanted)) {
            chooseSubtitle(kExternalBase + static_cast<int>(index));
            return;
        }
    }
}

void PlayerTracks::applyStyle() {
    const QJsonObject settings = data_.settings.value();
    const auto set = [this](const QByteArray& name, const QByteArray& value) {
        static_cast<void>(player_.setPropertyString(name, value));
    };
    const int scale = std::clamp(settings.value(u"subtitleScalePercent"_s).toInt(100), 50, 200);
    set("sub-scale", QByteArray::number(scale / 100.0, 'f', 2));
    const QString family = settings.value(u"subtitleFontFamily"_s).toString();
    set("sub-font", family.isEmpty() ? QByteArrayLiteral("sans-serif") : family.toUtf8());
    // mpv's own border default is 3; the steps are none, thin, normal, thick.
    static const double borders[] = {0.0, 1.5, 3.0, 4.5};
    const QString outline = settings.value(u"subtitleOutline"_s).toString();
    const QStringList steps{u"none"_s, u"thin"_s, u"normal"_s, u"thick"_s};
    const int step = steps.indexOf(outline) < 0 ? 2 : static_cast<int>(steps.indexOf(outline));
    set("sub-border-size", QByteArray::number(borders[step], 'f', 1));
    set("sub-shadow-offset", settings.value(u"subtitleShadow"_s).toBool(true) ? "1.0" : "0.0");
}

}  // namespace halo::app
