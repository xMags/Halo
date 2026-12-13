#include "device/DeviceRecords.h"

#include "addons/AddonProtocol.h"

#include <QHash>
#include <QJsonValue>
#include <QSet>
#include <QUrl>

#include <cmath>
#include <functional>
#include <utility>

namespace halo::core::device {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

constexpr qsizetype kMaxWatchStateNameLength = 512;

/// A browser's `new URL(value)` succeeds: an absolute URL of any scheme.
bool isUrl(const QString& text) {
    const QUrl url(text, QUrl::TolerantMode);
    return url.isValid() && !url.isRelative() && !url.scheme().isEmpty();
}

bool nonNegativeFinite(double value) {
    return std::isfinite(value) && value >= 0.0;
}

using Check = std::function<bool(const QJsonValue&)>;

bool shortString(const QJsonValue& value, qsizetype minimum, qsizetype maximum) {
    if (!value.isString()) {
        return false;
    }
    const qsizetype length = value.toString().size();
    return length >= minimum && length <= maximum;
}

}  // namespace

QString addonUrlsProblem(const QStringList& urls) {
    if (urls.size() > kMaxAddons) {
        return u"at most %1 addons can be installed"_s.arg(kMaxAddons);
    }
    QSet<QString> seen;
    for (const QString& url : urls) {
        if (!addons::isHttpUrl(url)) {
            return u"not an addon URL: %1"_s.arg(url);
        }
        if (seen.contains(url)) {
            return u"duplicate transportUrl: %1"_s.arg(url);
        }
        seen.insert(url);
    }
    return {};
}

QString libraryItemProblem(const LibraryItem& item) {
    if (item.id.isEmpty() || item.type.isEmpty() || item.name.isEmpty()) {
        return u"library item needs an id, type and name"_s;
    }
    if (item.poster.has_value() && !isUrl(*item.poster)) {
        return u"library item poster must be a URL"_s;
    }
    if (item.addedAt <= 0 || item.updatedAt <= 0) {
        return u"library item timestamps must be positive integers"_s;
    }
    if (item.removedAt.has_value() && *item.removedAt <= 0) {
        return u"library item removedAt must be a positive integer"_s;
    }
    return {};
}

QString watchStateProblem(const WatchState& state) {
    if (state.videoId.isEmpty() || state.itemId.isEmpty()) {
        return u"watch state needs a videoId and itemId"_s;
    }
    if (!nonNegativeFinite(state.positionSec) || !nonNegativeFinite(state.durationSec)) {
        return u"watch state position and duration must be non-negative numbers"_s;
    }
    if (state.name.has_value() &&
        (state.name->isEmpty() || state.name->size() > kMaxWatchStateNameLength)) {
        return u"watch state name must be 1 to 512 characters"_s;
    }
    if (state.poster.has_value() && !isUrl(*state.poster)) {
        return u"watch state poster must be a URL"_s;
    }
    if (state.removedAt.has_value() && *state.removedAt <= 0) {
        return u"watch state removedAt must be a positive integer"_s;
    }
    if (state.updatedAt <= 0) {
        return u"watch state updatedAt must be a positive integer"_s;
    }
    return {};
}

QString settingsProblem(const QJsonObject& value, qint64 updatedAt) {
    if (updatedAt <= 0) {
        return u"settings updatedAt must be a positive integer"_s;
    }
    const auto oneOf = [](std::initializer_list<QString> allowed) -> Check {
        QStringList words(allowed);
        return [words](const QJsonValue& v) { return v.isString() && words.contains(v.toString()); };
    };
    const std::pair<QString, Check> checks[] = {
        {u"preferredAudioLang"_s, [](const QJsonValue& v) { return shortString(v, 0, 8); }},
        {u"preferredSubtitleLang"_s, [](const QJsonValue& v) { return shortString(v, 0, 8); }},
        {u"secondaryAudioLang"_s, [](const QJsonValue& v) { return shortString(v, 0, 8); }},
        {u"secondarySubtitleLang"_s, [](const QJsonValue& v) { return shortString(v, 0, 8); }},
        {u"videoFitMode"_s, oneOf({u"cover"_s, u"contain"_s})},
        {u"subtitleScalePercent"_s,
         [](const QJsonValue& v) {
             if (!v.isDouble()) {
                 return false;
             }
             const double n = v.toDouble();
             return std::trunc(n) == n && n >= 50 && n <= 200;
         }},
        {u"subtitleFontFamily"_s, [](const QJsonValue& v) { return shortString(v, 1, 64); }},
        {u"subtitleOutline"_s, oneOf({u"none"_s, u"thin"_s, u"normal"_s, u"thick"_s})},
        {u"subtitleShadow"_s, [](const QJsonValue& v) { return v.isBool(); }},
        {u"subtitleColor"_s, oneOf({u"white"_s, u"yellow"_s, u"grey"_s})},
        {u"subtitleBackground"_s, [](const QJsonValue& v) { return v.isBool(); }},
        {u"subtitlePreferredOnly"_s, [](const QJsonValue& v) { return v.isBool(); }},
        {u"subtitlePositionPercent"_s,
         [](const QJsonValue& v) {
             if (!v.isDouble()) {
                 return false;
             }
             const double n = v.toDouble();
             return std::trunc(n) == n && n >= 0 && n <= 30;
         }},
        {u"playbackRate"_s,
         [](const QJsonValue& v) {
             if (!v.isDouble()) {
                 return false;
             }
             const double n = v.toDouble();
             return std::isfinite(n) && n >= 0.25 && n <= 4;
         }},
        {u"autoplayNextEpisode"_s, [](const QJsonValue& v) { return v.isBool(); }},
        {u"catalogLanguage"_s, [](const QJsonValue& v) { return shortString(v, 1, 64); }},
    };
    for (const auto& [key, valid] : checks) {
        if (value.contains(key) && !valid(value.value(key))) {
            return u"invalid setting: %1"_s.arg(key);
        }
    }
    return {};
}

QList<LibraryItem> mergeLibrary(const QList<LibraryItem>& stored,
                                const QList<LibraryItem>& incoming) {
    QList<LibraryItem> merged = stored;
    QHash<QString, qsizetype> at;
    for (qsizetype i = 0; i < merged.size(); ++i) {
        at.insert(merged.at(i).id, i);
    }
    for (const LibraryItem& item : incoming) {
        const auto found = at.constFind(item.id);
        if (found == at.constEnd()) {
            at.insert(item.id, merged.size());
            merged.append(item);
            continue;
        }
        LibraryItem& existing = merged[*found];
        if (item.updatedAt > existing.updatedAt) {
            const QString type = existing.type;
            existing = item;
            existing.type = type;
        }
    }
    return merged;
}

QList<WatchState> mergeWatchStates(const QList<WatchState>& stored,
                                   const QList<WatchState>& incoming) {
    QList<WatchState> merged = stored;
    QHash<QString, qsizetype> at;
    for (qsizetype i = 0; i < merged.size(); ++i) {
        at.insert(merged.at(i).videoId, i);
    }
    for (const WatchState& state : incoming) {
        const auto found = at.constFind(state.videoId);
        if (found == at.constEnd()) {
            at.insert(state.videoId, merged.size());
            merged.append(state);
            continue;
        }
        if (state.updatedAt > merged.at(*found).updatedAt) {
            merged[*found] = state;
        }
    }
    return merged;
}

QList<WatchState> liveWatchStates(const QList<WatchState>& states) {
    QList<WatchState> live;
    for (const WatchState& state : states) {
        if (!state.removedAt.has_value()) {
            live.append(state);
        }
    }
    return live;
}

}  // namespace halo::core::device
