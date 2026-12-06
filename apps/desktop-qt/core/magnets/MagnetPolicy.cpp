#include "magnets/MagnetPolicy.h"

#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <cmath>

namespace halo::core {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

MagnetCard note(MagnetCardTone tone, const QString& title, const QString& secondary) {
    MagnetCard card;
    card.tone = tone;
    card.title = title;
    card.secondary = secondary;
    return card;
}

MagnetCard errorCard() {
    MagnetCard card = note(MagnetCardTone::Bad, u"Couldn't check this torrent"_s,
                           u"The server did not answer. Try again in a moment."_s);
    card.action = MagnetCardAction::Retry;
    card.actionLabel = u"Try again"_s;
    return card;
}

MagnetCard readyCard(const MagnetRequest& request,
                     const std::function<QString(std::optional<qint64>)>& formatSize) {
    const auto file = largestMagnetFile(request.files);
    // A ready answer always lists files (`readMagnet` refuses one without).
    if (!file.has_value()) {
        return errorCard();
    }
    const auto size = [&formatSize](qint64 bytes) {
        return formatSize(bytes > 0 ? std::optional<qint64>(bytes) : std::nullopt);
    };
    if (!request.identified.has_value()) {
        MagnetCard card = note(
            MagnetCardTone::Warn, u"Unidentified video"_s,
            u"Halo could not tell which film or series this is. It won't be added to your history."_s);
        card.mono = file->name;
        card.tail = size(file->sizeBytes);
        card.action = MagnetCardAction::PlayUnidentified;
        card.actionLabel = u"Play as unidentified video"_s;
        card.unidentifiedFile = file;
        return card;
    }
    const MagnetIdentity& identity = *request.identified;
    MagnetCard card = note(MagnetCardTone::Accent, identity.name, QString());
    card.showsPoster = true;
    card.identity = identity;
    card.action = MagnetCardAction::OpenTitle;
    card.actionLabel = u"Open title"_s;
    if (identity.type != u"series"_s) {
        card.mono = u"MOVIE"_s;
        card.plain = identity.year.value_or(QString());
        card.tail = size(file->sizeBytes);
        card.secondary = file->name;
        return card;
    }
    // Only files with a season and an episode can be offered, so only those are counted.
    QList<int> seasons;
    int episodes = 0;
    qint64 bytes = 0;
    for (const MagnetFile& candidate : request.files) {
        if (!candidate.season.has_value() || !candidate.episode.has_value()) {
            continue;
        }
        if (!seasons.contains(*candidate.season)) {
            seasons.append(*candidate.season);
        }
        episodes += 1;
        bytes += candidate.sizeBytes;
    }
    card.mono = u"SERIES"_s;
    card.plain = seasons.size() == 1  ? u"Season %1"_s.arg(seasons.first())
                 : seasons.size() > 1 ? u"%1 seasons"_s.arg(seasons.size())
                                      : QString();
    card.tail = u"%1 %2 · %3"_s.arg(episodes)
                    .arg(episodes == 1 ? u"episode"_s : u"episodes"_s)
                    .arg(size(episodes > 0 ? bytes : request.sizeBytes));
    card.secondary = u"Open the title to pick an episode."_s;
    return card;
}

MagnetCard answeredCard(const MagnetCardInput& input, const MagnetRequest& request) {
    switch (request.state) {
    case MagnetState::Ready:
        return readyCard(request, input.formatSize);
    case MagnetState::NotCached:
        return note(
            MagnetCardTone::Warn, u"This torrent isn't ready"_s,
            input.cachedOnly
                ? u"The server's debrid account doesn't have it yet. Try another magnet for the same title."_s
                : u"The server's debrid account couldn't start it. Try another magnet for the same title."_s);
    case MagnetState::NoVideo:
        return note(MagnetCardTone::Bad, u"No video in this torrent"_s,
                    u"Halo only plays video files. Nothing was added."_s);
    case MagnetState::TooLarge:
        return note(MagnetCardTone::Bad, u"This torrent is too large"_s,
                    u"It is bigger than the 100 GB the server accepts."_s);
    case MagnetState::Downloading: {
        const double fraction =
            std::isfinite(request.progress) ? std::min(1.0, std::max(0.0, request.progress)) : 0.0;
        MagnetCard card =
            note(MagnetCardTone::Accent, u"Getting this torrent ready…"_s,
                 u"You can leave this page; paste the magnet again to check on it."_s);
        card.mono = request.name.isEmpty() ? input.linkName : request.name;
        card.progress = fraction;
        card.tail = u"%1%"_s.arg(static_cast<int>(std::floor(fraction * 100)));
        card.action = MagnetCardAction::Cancel;
        card.actionLabel = u"Cancel"_s;
        return card;
    }
    case MagnetState::Failed:
        break;
    }
    if (request.reason == u"unidentified"_s) {
        return note(MagnetCardTone::Bad, u"Can't open this magnet"_s,
                    u"Halo could not tell which film or series this is."_s);
    }
    // Another failure (the debrid service refused, the torrent went away) is tried again by asking
    // again.
    return errorCard();
}

std::optional<int> wholeNumber(const QString& text) {
    static const QRegularExpression pattern(u"^\\d{1,9}\\z"_s);
    return pattern.match(text).hasMatch() ? std::optional(text.toInt()) : std::nullopt;
}

struct EpisodeNumbers {
    int season;
    int episode;
};

/// `<metaId>:<season>:<episode>`, exactly.
std::optional<EpisodeNumbers> episodeOf(const QString& videoId, const QString& metaId) {
    if (metaId.isEmpty() || videoId.size() <= metaId.size() + 1 || !videoId.startsWith(metaId) ||
        videoId.at(metaId.size()) != u':') {
        return std::nullopt;
    }
    const QString rest = videoId.mid(metaId.size() + 1);
    const qsizetype colon = rest.indexOf(u':');
    if (colon < 0) {
        return std::nullopt;
    }
    const auto season = wholeNumber(rest.left(colon));
    const auto episode = wholeNumber(rest.mid(colon + 1));
    if (!season.has_value() || !episode.has_value()) {
        return std::nullopt;
    }
    return EpisodeNumbers{*season, *episode};
}

}  // namespace

QString magnetToneName(MagnetCardTone tone) {
    switch (tone) {
    case MagnetCardTone::Accent:
        return u"accent"_s;
    case MagnetCardTone::Warn:
        return u"warn"_s;
    case MagnetCardTone::Bad:
        return u"bad"_s;
    case MagnetCardTone::Mute:
        break;
    }
    return u"mute"_s;
}

QString magnetActionName(MagnetCardAction action) {
    switch (action) {
    case MagnetCardAction::OpenTitle:
        return u"openTitle"_s;
    case MagnetCardAction::Cancel:
        return u"cancel"_s;
    case MagnetCardAction::PlayUnidentified:
        return u"playUnidentified"_s;
    case MagnetCardAction::Retry:
        return u"retry"_s;
    case MagnetCardAction::None:
        break;
    }
    return u"none"_s;
}

std::optional<MagnetFile> largestMagnetFile(const QList<MagnetFile>& files) {
    std::optional<MagnetFile> best;
    for (const MagnetFile& file : files) {
        if (!best.has_value() || file.sizeBytes > best->sizeBytes) {
            best = file;
        }
    }
    return best;
}

MagnetCard buildMagnetCard(const MagnetCardInput& input) {
    switch (input.phase) {
    case MagnetPhase::Unavailable:
        return note(MagnetCardTone::Mute, u"Magnet links aren't available"_s,
                    u"This server doesn't open magnet links for your account."_s);
    case MagnetPhase::Checking: {
        MagnetCard card = note(MagnetCardTone::Accent, u"Checking this torrent…"_s,
                               u"Looking for a video file."_s);
        card.mono = input.linkName;
        return card;
    }
    case MagnetPhase::Failed:
        return errorCard();
    case MagnetPhase::Stopped: {
        MagnetCard card = note(MagnetCardTone::Mute, u"Stopped getting this torrent ready"_s,
                               u"Nothing more is fetched for it."_s);
        card.action = MagnetCardAction::Retry;
        card.actionLabel = u"Start again"_s;
        return card;
    }
    case MagnetPhase::Answered:
        break;
    }
    return input.request.has_value() ? answeredCard(input, *input.request) : errorCard();
}

std::optional<MagnetFile> magnetFileFor(const MagnetRequest& magnet, const QString& type,
                                        const QString& videoId) {
    if (magnet.state != MagnetState::Ready || !magnet.identified.has_value() ||
        magnet.files.isEmpty() || type != magnet.identified->type) {
        return std::nullopt;
    }
    const MagnetIdentity& identity = *magnet.identified;
    if (type == u"movie"_s) {
        return videoId == identity.id ? largestMagnetFile(magnet.files) : std::nullopt;
    }
    if (type != u"series"_s) {
        return std::nullopt;
    }
    const auto wanted = episodeOf(videoId, identity.id);
    if (!wanted.has_value()) {
        return std::nullopt;
    }
    QList<MagnetFile> same;
    for (const MagnetFile& file : magnet.files) {
        if (file.season == wanted->season && file.episode == wanted->episode) {
            same.append(file);
        }
    }
    return largestMagnetFile(same);
}

}  // namespace halo::core
