#include "models/PlayerTracks.h"

#include "rules/RequestHeaders.h"
#include "subtitles/Languages.h"
#include "subtitles/SubtitleLook.h"
#include "subtitles/TrackGroups.h"
#include "subtitles/TrackTitles.h"
#include "subtitles/VideoHash.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QPointer>
#include <QSet>
#include <QThreadPool>
#include <QTimer>
#include <QUrl>

#include <algorithm>
#include <cmath>
#include <iterator>

namespace halo::app {

namespace {

Q_LOGGING_CATEGORY(lcTracks, "halo.tracks")

using Qt::Literals::StringLiterals::operator""_s;

QString labelOf(const QString& language, const QString& title, int id) {
    QString label =
        language.isEmpty() ? QObject::tr("Track %1").arg(id) : core::trackLanguageName(language);
    if (!title.isEmpty() && title.compare(label, Qt::CaseInsensitive) != 0) {
        label += u" · "_s + title;
    }
    return label;
}

/// A track's own name, else its language, else its number.
QString titleOf(const QString& language, const QString& title, int id) {
    const QString name = title.trimmed();
    if (!name.isEmpty()) {
        return name;
    }
    return language.isEmpty() ? QObject::tr("Track %1").arg(id) : core::trackLanguageName(language);
}

/// The line under a track's name: its language when the name is something
/// else, and its channels. The codec is the row's badge, not repeated here.
QString noteOf(const QString& language, const QString& title, int channels) {
    QStringList parts;
    if (!language.isEmpty() && !title.trimmed().isEmpty()) {
        parts.append(core::trackLanguageName(language));
    }
    if (channels > 0) {
        parts.append(QObject::tr("%1 ch").arg(channels));
    }
    return parts.join(u" \u00B7 "_s);
}

/// The furthest either delay goes, in seconds.
constexpr double kDelayLimitSeconds = 5.0;

/// Seconds kept to the hundredth, within the limit.
double delayOf(double seconds) {
    return std::round(std::clamp(seconds, -kDelayLimitSeconds, kDelayLimitSeconds) * 100.0) / 100.0;
}

}  // namespace

PlayerTracks::PlayerTracks(AppData& data, mpv::MpvPlayer& player, core::SubtitleMemory& memory,
                           core::LocalPrefs& prefs, QObject* parent)
    : QObject(parent), data_(data), player_(player), memory_(memory), prefs_(prefs) {
    connect(&player_, &mpv::MpvPlayer::fileLoaded, this, [this] {
        fileReady_ = true;
        // The delays belong to one file.
        setDelay(0.0);
        setAudioDelay(0.0);
        applyPreferences(read());
        addSavedSubtitle();
        refresh();
        restoreRemembered();
        applyExternalPreference();
        applyStyle();
    });
    // A change in Settings shows on the playing file at once.
    connect(&data_.settings, &core::SyncedSettings::changed, this, [this] {
        applyStyle();
        // Which add-on subtitles are listed follows the languages wanted.
        if (fileReady_) {
            refresh();
        }
    });
    connect(&prefs_, &core::LocalPrefs::changed, this, [this](const QString& key) {
        if (key == u"subtitleTrackStyling"_s) {
            applyStyle();
        }
    });
    connect(&player_, &mpv::MpvPlayer::commandFinished, this, [this](quint64 id, int status) {
        if (savedSubtitleCommand_ != 0 && id == savedSubtitleCommand_) {
            savedSubtitleCommand_ = 0;
            if (status < 0) {
                emit notice(tr("Could not load the subtitle saved with this download."));
            }
            refresh();
            return;
        }
        const auto found = adding_.constFind(id);
        if (found == adding_.constEnd()) {
            return;
        }
        const int index = found.value();
        adding_.remove(id);
        if (status < 0 && index >= 0 && index < externals_.size()) {
            externals_[index].trackId = 0;
            emit notice(
                tr("Could not load this subtitle. You can retry it or choose another variant."));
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
        track.codec = player_.propertyString(base + "codec");
        track.channels = player_.propertyString(base + "demux-channel-count").toInt();
        track.external = player_.propertyString(base + "external") == u"yes"_s;
        track.selected = player_.propertyString(base + "selected") == u"yes"_s;
        if (track.type == u"audio"_s || track.type == u"sub"_s) {
            tracks.append(track);
        }
    }
    return tracks;
}

QStringList PlayerTracks::wantedLanguages(const QString& firstKey,
                                          const QString& secondKey) const {
    const QJsonObject settings = data_.settings.value();
    const QString first = settings.value(firstKey).toString();
    if (first.isEmpty()) {
        return {};
    }
    return {first, settings.value(secondKey).toString()};
}

QStringList PlayerTracks::wantedSubtitleLanguages() const {
    return wantedLanguages(u"preferredSubtitleLang"_s, u"secondarySubtitleLang"_s);
}

bool PlayerTracks::subtitleListed(const QString& language, bool selected) const {
    const QStringList wanted = wantedSubtitleLanguages();
    // A track without a tag may be the only one, or the forced one: kept.
    if (selected || showAllLanguages_ || language.trimmed().isEmpty() || wanted.isEmpty() ||
        !data_.settings.value().value(u"subtitlePreferredOnly"_s).toBool(false)) {
        return true;
    }
    return core::languageRank(language, wanted) >= 0;
}

void PlayerTracks::applyPreferences(const QList<Track>& tracks) {
    // The track of `type` in the most wanted language (the first such
    // track), with its rank; {0, -1} when none speaks one.
    const auto best = [&tracks](const QString& type, const QStringList& wanted) {
        std::pair<int, int> found{0, -1};
        for (const Track& track : tracks) {
            if (track.type != type) {
                continue;
            }
            const int rank = core::languageRank(track.language, wanted);
            if (rank >= 0 && (found.second < 0 || rank < found.second)) {
                found = {track.id, rank};
            }
        }
        return found;
    };
    const auto [audio, audioRank] =
        best(u"audio"_s, wantedLanguages(u"preferredAudioLang"_s, u"secondaryAudioLang"_s));
    if (audioRank >= 0) {
        selectAudio(audio);
    }
    // Subtitles are off unless a language is wanted and a track speaks it.
    const auto [subtitle, subtitleRank] = best(u"sub"_s, wantedSubtitleLanguages());
    autoSubtitleRank_ = subtitleRank;
    // An app default, not a choice: it must not be remembered.
    chooseSubtitle(subtitle);
}

void PlayerTracks::refresh() {
    audio_.clear();
    subtitles_.clear();
    subtitles_.append(QVariantMap{{u"id"_s, 0},
                                  {u"label"_s, tr("Off")},
                                  {u"title"_s, tr("Off")},
                                  {u"note"_s, tr("No subtitles")},
                                  {u"codec"_s, QString()},
                                  {u"addon"_s, false},
                                  {u"selected"_s, true}});
    activeSubtitleLabel_ = tr("Off");
    activeSubtitleCodec_.clear();
    activeAudioLabel_.clear();
    QSet<int> selectedExternals;
    for (External& external : externals_) {
        external.trackId = 0;
    }
    hiddenFileSubtitles_ = 0;
    QList<core::LanguageTrack> fileLanguages;
    QVariantList fileEntries;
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
        // Shown without a release site's address; the raw title stays the key above.
        const QString shownTitle = core::cleanTrackTitle(track.title);
        const QString title = titleOf(track.language, shownTitle, track.id);
        const QVariantMap entry{{u"id"_s, track.id},
                                {u"label"_s, labelOf(track.language, shownTitle, track.id)},
                                {u"title"_s, title},
                                {u"note"_s, noteOf(track.language, shownTitle, track.channels)},
                                {u"codec"_s, track.codec.toUpper()},
                                {u"addon"_s, false},
                                {u"selected"_s, track.selected}};
        if (track.type == u"audio"_s) {
            if (track.selected) {
                activeAudioLabel_ = title;
            }
            audio_.append(entry);
        } else {
            if (!subtitleListed(track.language, track.selected)) {
                ++hiddenFileSubtitles_;
                continue;
            }
            if (track.selected) {
                turnOff();
                activeSubtitleLabel_ = title;
                activeSubtitleCodec_ = track.codec;
            }
            subtitles_.append(entry);
            fileLanguages.append({track.language, track.selected});
            fileEntries.append(entry);
        }
    }
    hiddenAddonSubtitles_ = 0;
    for (qsizetype index = 0; index < externals_.size(); ++index) {
        const External& external = externals_.at(index);
        const bool selected = selectedExternals.contains(static_cast<int>(index));
        if (!subtitleListed(external.language, selected)) {
            ++hiddenAddonSubtitles_;
            continue;
        }
        if (selected) {
            turnOff();
            activeSubtitleLabel_ = core::trackLanguageName(external.language);
            for (const Track& track : tracks) {
                if (track.id == external.trackId) {
                    activeSubtitleCodec_ = track.codec;
                }
            }
        }
        subtitles_.append(QVariantMap{
            {u"id"_s, kExternalBase + static_cast<int>(index)},
            {u"label"_s, core::trackLanguageName(external.language) + u" \u00B7 "_s + tr("add-on")},
            {u"title"_s, core::trackLanguageName(external.language)},
            {u"note"_s, external.addonName},
            {u"codec"_s, QString()},
            {u"addon"_s, true},
            {u"selected"_s, selected}});
    }
    addonSubtitles_ = groupExternals(selectedExternals);
    fileSubtitleGroups_.clear();
    const QList<core::LanguageGroup> groups =
        core::groupByLanguage(fileLanguages, wantedSubtitleLanguages());
    for (const core::LanguageGroup& group : groups) {
        QVariantList members;
        for (const qsizetype index : group.members) {
            members.append(fileEntries.at(index));
        }
        fileSubtitleGroups_.append(QVariantMap{{u"name"_s, group.name},
                                               {u"wanted"_s, group.rank >= 0},
                                               {u"selected"_s, group.selected},
                                               {u"tracks"_s, members}});
    }
    emit changed();
}

QVariantList PlayerTracks::groupExternals(const QSet<int>& selected) const {
    const QStringList wanted = wantedSubtitleLanguages();
    QVariantList groups;
    QStringList addonOrder;
    // Per add-on, in the order the add-ons answered; per language, in the
    // order each add-on listed them.
    QHash<QString, QStringList> languageOrder;
    QHash<QString, QVariantList> variants;
    QHash<QString, QString> addonNames;
    for (qsizetype index = 0; index < externals_.size(); ++index) {
        const External& external = externals_.at(index);
        if (!subtitleListed(external.language, selected.contains(static_cast<int>(index)))) {
            continue;
        }
        if (!addonOrder.contains(external.addonId)) {
            addonOrder.append(external.addonId);
            addonNames.insert(external.addonId, external.addonName);
        }
        const QString key = external.addonId + u'\n' + external.language;
        if (!languageOrder[external.addonId].contains(external.language)) {
            languageOrder[external.addonId].append(external.language);
        }
        variants[key].append(
            QVariantMap{{u"id"_s, kExternalBase + static_cast<int>(index)},
                        {u"key"_s, external.id},
                        {u"selected"_s, selected.contains(static_cast<int>(index))}});
    }
    for (const QString& addonId : addonOrder) {
        QStringList languages = languageOrder.value(addonId);
        // The wanted languages first, most wanted first, then by name.
        std::ranges::stable_sort(languages, [&wanted](const QString& a, const QString& b) {
            const auto order = [&wanted](const QString& language) {
                const int rank = core::languageRank(language, wanted);
                return rank < 0 ? static_cast<int>(wanted.size()) : rank;
            };
            if (order(a) != order(b)) {
                return order(a) < order(b);
            }
            return QString::localeAwareCompare(core::trackLanguageName(a), core::trackLanguageName(b)) < 0;
        });
        QVariantList rows;
        for (const QString& language : languages) {
            rows.append(QVariantMap{{u"lang"_s, language},
                                    {u"label"_s, core::trackLanguageName(language)},
                                    {u"wanted"_s, core::languageRank(language, wanted) >= 0},
                                    {u"variants"_s, variants.value(addonId + u'\n' + language)}});
        }
        groups.append(QVariantMap{{u"addonId"_s, addonId},
                                  {u"addonName"_s, addonNames.value(addonId)},
                                  {u"languages"_s, rows}});
    }
    return groups;
}

void PlayerTracks::showAllSubtitleLanguages() {
    if (showAllLanguages_) {
        return;
    }
    showAllLanguages_ = true;
    refresh();
}

void PlayerTracks::selectAudio(int id) {
    static_cast<void>(player_.setPropertyString("aid", QByteArray::number(id)));
    refresh();
}

void PlayerTracks::addExternal(int index) {
    const QString key = externals_.at(index).key;
    if (fetching_.contains(key)) {
        return;
    }
    fetching_.insert(key);
    const quint64 generation = generation_;
    files_.fetch(
        QUrl(externals_.at(index).url), [this, generation, key](std::optional<QString> path) {
            if (generation != generation_) {
                return;
            }
            fetching_.remove(key);
            // The list may have been read again meanwhile: the add-on's id finds it.
            const auto found = std::ranges::find(externals_, key, &External::key);
            if (found == externals_.end()) {
                return;
            }
            if (!path.has_value()) {
                emit notice(tr(
                    "Could not load this subtitle. You can retry it or choose another variant."));
                refresh();
                return;
            }
            // `sub-add` makes a new track every call, so it runs once per subtitle;
            // later choices switch to the track it made. The add-on's id rides in
            // the track title: its URLs change on every fetch, so they are no
            // identity.
            const QString flag = wantedExternal_ == key ? u"select"_s : u"auto"_s;
            const quint64 id =
                player_.commandAsync({u"sub-add"_s, *path, flag, found->key, found->language});
            if (id != 0) {
                adding_.insert(id, static_cast<int>(std::distance(externals_.begin(), found)));
            }
        });
}

void PlayerTracks::setDelay(double seconds) {
    const double rounded = delayOf(seconds);
    static_cast<void>(player_.setPropertyString("sub-delay", QByteArray::number(rounded, 'f', 2)));
    if (delay_ != rounded) {
        delay_ = rounded;
        emit delayChanged();
    }
}

void PlayerTracks::nudgeSubtitleDelay(double seconds) {
    setDelay(seconds == 0.0 ? 0.0 : delay_ + seconds);
}

void PlayerTracks::setSubtitleDelay(double seconds) {
    setDelay(seconds);
}

void PlayerTracks::setAudioDelay(double seconds) {
    const double rounded = delayOf(seconds);
    static_cast<void>(
        player_.setPropertyString("audio-delay", QByteArray::number(rounded, 'f', 2)));
    if (audioDelay_ != rounded) {
        audioDelay_ = rounded;
        emit delayChanged();
    }
}

void PlayerTracks::selectSubtitle(int id) {
    // Only a choice made by hand is remembered.
    handChosen_ = true;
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
        // A wait for the last video leaves the next one's alone.
        if (generation != generation_) {
            return;
        }
        restorePending_ = false;
        if (restored_) {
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
        QList<core::FileSubtitle> inFile;
        for (const Track& track : read()) {
            if (track.type == u"sub"_s && !track.external) {
                inFile.append({track.id, track.language, track.title});
            }
        }
        const std::optional<int> id = core::findRememberedFileSubtitle(*choice, inFile);
        if (!id.has_value()) {
            return false;
        }
        chooseSubtitle(*id);
        return true;
    }
    if (!externalsToo) {
        return false;
    }
    QList<core::OfferedSubtitle> offered;
    offered.reserve(externals_.size());
    for (const External& external : externals_) {
        offered.append({external.addonId, external.id});
    }
    if (const auto index = core::findRememberedSubtitle(choice->subtitleId, offered);
        index.has_value()) {
        chooseSubtitle(kExternalBase + static_cast<int>(*index));
        return true;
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
    wantedExternal_.clear();
    if (id >= kExternalBase) {
        const int index = id - kExternalBase;
        if (index < 0 || index >= externals_.size()) {
            return;
        }
        wantedExternal_ = externals_.at(index).key;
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
                                const QString& itemId, const QString& savedSubtitle) {
    ++generation_;
    videoId_ = videoId;
    itemId_ = itemId;
    savedSubtitle_ = savedSubtitle;
    savedSubtitleCommand_ = 0;
    // What the file and the add-ons have said so far belongs to the last video.
    fileReady_ = false;
    externalsReady_ = false;
    restored_ = false;
    restorePending_ = false;
    handChosen_ = false;
    autoSubtitleRank_ = -1;
    showAllLanguages_ = false;
    if (call_) {
        call_->cancel();
        call_.reset();
    }
    externals_.clear();
    adding_.clear();
    fetching_.clear();
    wantedExternal_.clear();
    files_.cancelAll();
    hashMatched_ = false;
    core::Backend* const client = data_.backend();
    const std::shared_ptr<core::HttpTransport> transport = data_.session().transport();
    if (client == nullptr || type.isEmpty() || videoId.isEmpty()) {
        addonState_ = u"none"_s;
        refresh();
        return;
    }
    addonState_ = u"searching"_s;
    const quint64 generation = generation_;
    const auto ask = [this, generation, type, videoId](core::SubtitleQuery query) {
        core::Backend* const current = data_.backend();
        if (generation != generation_ || current == nullptr) {
            return;
        }
        call_ = current->getSubtitles(
            type, videoId, query, [this, generation](core::Result<QJsonObject> answer) {
                if (generation != generation_) {
                    return;
                }
                addonState_ = u"done"_s;
                if (!answer.has_value()) {
                    refresh();
                    return;
                }
                externals_.clear();
                hashMatched_ = answer->value(u"hashMatched"_s).toBool();
                // One group of subtitles per add-on that answered.
                for (const QJsonValue& value : answer->value(u"results"_s).toArray()) {
                    const QJsonObject group = value.toObject();
                    const QJsonObject addon = group.value(u"addon"_s).toObject();
                    const QString addonId = addon.value(u"id"_s).toString();
                    const QString addonName = addon.value(u"name"_s).toString();
                    for (const QJsonValue& subtitle : group.value(u"subtitles"_s).toArray()) {
                        const QJsonObject row = subtitle.toObject();
                        const QString url = row.value(u"url"_s).toString();
                        if (url.isEmpty()) {
                            continue;
                        }
                        const QString id = row.value(u"id"_s).toVariant().toString();
                        externals_.append(External{core::addonSubtitleKey({addonId, id}), id,
                                                   url, row.value(u"lang"_s).toString(), 0,
                                                   addonId, addonName});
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
    // The file's hash makes the match exact; a host that refuses ranges is
    // asked about by name only.
    const bool remote = url.startsWith(u"http://"_s) || url.startsWith(u"https://"_s);
    if (!remote) {
        // A saved file is read from disk, away from the GUI thread. The answer
        // comes back through the application object, which outlives the pool's
        // threads, and goes no further if this object is gone; `ask` drops it
        // when another video has started meanwhile.
        const QUrl link(url);
        const QString path = link.isLocalFile() ? link.toLocalFile() : url;
        QPointer<PlayerTracks> self(this);
        QThreadPool::globalInstance()->start([self, path, ask, base]() mutable {
            const std::optional<core::VideoHash> hashed = core::computeVideoHashOfFile(path);
            QMetaObject::invokeMethod(
                QCoreApplication::instance(),
                [self, ask, base, hashed]() mutable {
                    if (self.isNull()) {
                        return;
                    }
                    if (hashed.has_value()) {
                        base.videoHash = hashed->hash;
                        base.videoSize = hashed->size;
                    }
                    ask(base);
                },
                Qt::QueuedConnection);
        });
        return;
    }
    if (!transport) {
        ask(base);
        return;
    }
    call_ = core::computeVideoHash(
        *transport, url,
        [ask, base](core::Result<core::VideoHash> hashed) mutable {
            if (hashed.has_value()) {
                base.videoHash = hashed->hash;
                base.videoSize = hashed->size;
            } else {
                // The kind and status only: the message names the play link,
                // which can carry an account's key.
                qCInfo(lcTracks).noquote()
                    << "no fingerprint for this stream; subtitles matched by name:"
                    << core::errorKindName(hashed.error().kind) << hashed.error().status;
            }
            ask(base);
        },
        core::headersFromLines(headerLines));
}

void PlayerTracks::addSavedSubtitle() {
    if (savedSubtitle_.isEmpty()) {
        return;
    }
    // After the preferences, which set `sid` at once: added first, a quick
    // local file could be selected and then turned off by them. As the first
    // choice it keeps the add-ons' subtitles from taking over when they come.
    autoSubtitleRank_ = 0;
    savedSubtitleCommand_ = player_.commandAsync(
        {u"sub-add"_s, savedSubtitle_, u"select"_s, u"Downloaded"_s});
}

void PlayerTracks::applyExternalPreference() {
    // Never over a choice made by hand or put back, nor over the file's own
    // subtitle in the first language; over one in the second language only
    // with the first.
    const QStringList wanted = wantedSubtitleLanguages();
    if (restored_ || handChosen_ || wanted.isEmpty() || externals_.isEmpty() ||
        autoSubtitleRank_ == 0) {
        return;
    }
    // The add-ons list their best guess first: the first of the best rank.
    int chosen = -1;
    int chosenRank = -1;
    for (qsizetype index = 0; index < externals_.size(); ++index) {
        const int rank = core::languageRank(externals_.at(index).language, wanted);
        if (rank >= 0 && (chosenRank < 0 || rank < chosenRank)) {
            chosen = static_cast<int>(index);
            chosenRank = rank;
        }
    }
    if (chosen < 0 || (autoSubtitleRank_ >= 0 && chosenRank >= autoSubtitleRank_)) {
        return;
    }
    autoSubtitleRank_ = chosenRank;
    chooseSubtitle(kExternalBase + chosen);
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
    const auto color = static_cast<std::size_t>(core::subtitleColorIndex(settings));
    set("sub-color", core::kSubtitleColors.at(color).hex);
    // 100 is the line's usual place, in percent of the picture's height.
    set("sub-pos", QByteArray::number(100 - core::subtitleRaise(settings)));
    // One dark box behind the whole line; mpv builds before that style draw
    // a box behind each glyph run instead.
    if (core::subtitleBackground(settings)) {
        set("sub-back-color", "#B3000000");
        if (!player_.setPropertyString("sub-border-style", "background-box")) {
            set("sub-border-style", "opaque-box");
        }
    } else {
        set("sub-border-style", "outline-and-shadow");
    }
    // A styled track keeps its own look with Track styling on, taking only the
    // size; off, the settings above replace its look. Older mpv builds lack
    // `scale` and take `yes`.
    if (prefs_.subtitleTrackStyling()) {
        if (!player_.setPropertyString("sub-ass-override", "scale")) {
            set("sub-ass-override", "yes");
        }
    } else {
        set("sub-ass-override", "force");
    }
}

}  // namespace halo::app
