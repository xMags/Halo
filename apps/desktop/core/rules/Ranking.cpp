#include "rules/Ranking.h"

#include "api/Bounded.h"
#include "api/Json.h"

#include <QJsonArray>

#include <algorithm>
#include <cmath>

namespace halo::core {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

int fitTier(SourceFit fit) {
    return static_cast<int>(fit);
}

struct Ranked {
    std::size_t index;
    const RankableSource* source;
    SourceFit fit;
    bool oversized;
};

/// Negative when `a` ranks first.
int compareRanked(const Ranked& a, const Ranked& b) {
    const auto cachedKey = [](const RankableSource& source) {
        return source.cached == true ? 0 : 1;
    };
    if (const int cached = cachedKey(*a.source) - cachedKey(*b.source); cached != 0) {
        return cached;
    }
    if (const int tier = fitTier(a.fit) - fitTier(b.fit); tier != 0) {
        return tier;
    }
    // Nothing in this tier plays smoothly: the lightest file buffers least.
    if (a.fit == SourceFit::OverBudget) {
        if (a.source->neededMbps != b.source->neededMbps) {
            return a.source->neededMbps < b.source->neededMbps ? -1 : 1;
        }
        return qualityRank(a.source->quality) - qualityRank(b.source->quality);
    }
    if (const int quality = qualityRank(a.source->quality) - qualityRank(b.source->quality);
        quality != 0) {
        return quality;
    }
    if (a.oversized != b.oversized) {
        return a.oversized ? 1 : -1;
    }
    if (a.source->hdr != b.source->hdr) {
        return a.source->hdr ? -1 : 1;
    }
    // Past the ceiling the extra size buys little: the smallest oversized
    // file first. Below it, bitrate is the quality signal left: the largest
    // first.
    const qint64 sizeA = a.source->sizeBytes.value_or(0);
    const qint64 sizeB = b.source->sizeBytes.value_or(0);
    if (sizeA == sizeB) {
        return 0;
    }
    const bool aLarger = sizeA > sizeB;
    return aLarger != a.oversized ? -1 : 1;
}

double clampLine(double mbps) {
    return std::min(kMaxLineMbps, std::max(kMinLineMbps, mbps));
}

bool isReading(double mbps) {
    return std::isfinite(mbps) && mbps > 0.0;
}

double boundedOrZero(double value, double max) {
    if (!std::isfinite(value) || value <= 0.0 || value > max) {
        return 0.0;
    }
    return value;
}

/// JavaScript's `Math.round`: halves go up.
double roundHalfUp(double value) {
    return std::floor(value + 0.5);
}

}  // namespace

QString fitName(SourceFit fit) {
    switch (fit) {
    case SourceFit::Fits:
        return u"fits"_s;
    case SourceFit::OverBudget:
        break;
    }
    return u"overBudget"_s;
}

double budgetMbps(double lineMbps) {
    return (lineMbps > 0.0 ? lineMbps : kAssumedLineMbps) * kLineHeadroom;
}

double neededMbps(const std::optional<qint64>& sizeBytes, double runtimeSeconds) {
    if (!sizeBytes.has_value() || !(*sizeBytes > 0) || !(runtimeSeconds > 0.0)) {
        return 0.0;
    }
    return (static_cast<double>(*sizeBytes) * 8.0) / runtimeSeconds / 1'000'000.0;
}

SourceFit sourceFit(const RankableSource& source, const RankingDevice& device) {
    if (source.neededMbps > 0.0 && source.neededMbps > budgetMbps(device.lineMbps)) {
        return SourceFit::OverBudget;
    }
    return SourceFit::Fits;
}

double oversizedMbps(Quality quality) {
    switch (quality) {
    case Quality::P2160:
        return 45.0;
    case Quality::P1440:
        return 30.0;
    case Quality::P1080:
        return 20.0;
    case Quality::P720:
        return 10.0;
    case Quality::P480:
    case Quality::Sd:
        break;
    }
    return 5.0;
}

bool isOversized(const RankableSource& source) {
    if (!source.quality.has_value()) {
        return false;
    }
    const double mbps = source.neededMbps > 0.0
                            ? source.neededMbps
                            : neededMbps(source.sizeBytes, kAssumedRuntimeSeconds);
    return mbps > oversizedMbps(*source.quality);
}

std::vector<SourceRank> rankSources(std::span<const RankableSource> sources,
                                    const RankingDevice& device) {
    std::vector<Ranked> ranked;
    ranked.reserve(sources.size());
    for (std::size_t index = 0; index < sources.size(); ++index) {
        ranked.push_back({index, &sources[index], sourceFit(sources[index], device),
                          isOversized(sources[index])});
    }
    std::ranges::sort(ranked, [](const Ranked& a, const Ranked& b) {
        const int order = compareRanked(a, b);
        return order != 0 ? order < 0 : a.index < b.index;
    });
    std::vector<SourceRank> answer(sources.size());
    for (std::size_t position = 0; position < ranked.size(); ++position) {
        answer[ranked[position].index] = {static_cast<int>(position), ranked[position].fit};
    }
    return answer;
}

double foldLineSpeed(double previousMbps, double sessionPeakMbps, bool stalled) {
    if (!isReading(sessionPeakMbps)) {
        return isReading(previousMbps) ? clampLine(previousMbps) : 0.0;
    }
    if (!isReading(previousMbps)) {
        return clampLine(sessionPeakMbps);
    }
    if (sessionPeakMbps > previousMbps || stalled) {
        return clampLine(sessionPeakMbps);
    }
    return clampLine(previousMbps);
}

StreamRankingInput normalizeRankingInput(const StreamRankingInput& input) {
    StreamRankingInput normalized;
    normalized.lineMbps = roundHalfUp(boundedOrZero(input.lineMbps, kMaxLineMbps) * 100.0) / 100.0;
    normalized.runtimeSeconds =
        static_cast<int>(roundHalfUp(boundedOrZero(input.runtimeSeconds, kMaxRuntimeSeconds)));
    return normalized;
}

bool sameRankingInput(const StreamRankingInput& a, const StreamRankingInput& b) {
    return a.lineMbps == b.lineMbps && a.runtimeSeconds == b.runtimeSeconds;
}

RankableSource rankableStream(const QJsonObject& stream, double runtimeSeconds) {
    const StreamInfo info = parseStreamInfo(stream);
    return {info.cached, info.quality, info.dynamicRange.has_value(), info.sizeBytes,
            neededMbps(info.sizeBytes, runtimeSeconds)};
}

QJsonObject rankStreamResults(QJsonObject result, const StreamRankingInput& input) {
    const StreamRankingInput ranking = normalizeRankingInput(input);
    const QJsonArray groups = result.value(u"results"_s).toArray();
    std::vector<RankableSource> sources;
    for (const QJsonValue& group : groups) {
        for (const QJsonValue& stream : group.toObject().value(u"streams"_s).toArray()) {
            sources.push_back(rankableStream(stream.toObject(), ranking.runtimeSeconds));
        }
    }
    const std::vector<SourceRank> ranks =
        rankSources(sources, {ranking.lineMbps});

    std::size_t next = 0;
    QJsonArray annotated;
    for (const QJsonValue& groupValue : groups) {
        QJsonObject group = groupValue.toObject();
        QJsonArray streams;
        for (const QJsonValue& streamValue : group.value(u"streams"_s).toArray()) {
            QJsonObject stream = streamValue.toObject();
            const SourceRank& rank = ranks[next++];
            stream.insert(u"halo"_s,
                          QJsonObject{{u"rank"_s, rank.rank}, {u"fit"_s, fitName(rank.fit)}});
            streams.append(stream);
        }
        group.insert(u"streams"_s, streams);
        annotated.append(group);
    }
    result.insert(u"results"_s, annotated);
    return result;
}

std::optional<SourceRank> readSourceRank(const QJsonValue& value) {
    if (!value.isObject()) {
        return std::nullopt;
    }
    const QJsonObject object = value.toObject();
    const QJsonValue rank = object.value(u"rank"_s);
    constexpr double kMaxSafeInteger = 9007199254740991.0;
    if (!rank.isDouble() || rank.toDouble() < 0.0 || rank.toDouble() > kMaxSafeInteger ||
        rank.toDouble() != std::floor(rank.toDouble())) {
        return std::nullopt;
    }
    QString fit = json::optionalString(object, u"fit"_s).value_or(QString());
    // An older server's retired screen fit: the screen ranks nothing now.
    if (fit == u"exceedsScreen"_s) {
        fit = fitName(SourceFit::Fits);
    }
    for (const SourceFit candidate : {SourceFit::Fits, SourceFit::OverBudget}) {
        if (fit == fitName(candidate)) {
            const std::optional<int> place = boundedCast<int>(rank.toDouble());
            if (!place.has_value()) {
                return std::nullopt;
            }
            return SourceRank{*place, candidate};
        }
    }
    return std::nullopt;
}

}  // namespace halo::core
