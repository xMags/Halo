#include "art/ArtworkUrl.h"

#include <QLatin1StringView>

#include <algorithm>
#include <array>

namespace halo::core {

namespace {

using Qt::Literals::StringLiterals::operator""_L1;

constexpr QLatin1StringView kTmdbBase = "https://image.tmdb.org/t/p/"_L1;
constexpr QLatin1StringView kOriginal = "original/"_L1;
/// The widths TMDB serves any image at.
constexpr std::array kTmdbWidths{92, 154, 185, 300, 342, 500, 780, 1280};
/// metahub's poster tiers: small, medium and large.
constexpr std::array kMetahubPosterWidths{300, 500, 780};
constexpr std::array kMetahubPosterBases{"https://images.metahub.space/poster/"_L1,
                                         "https://live.metahub.space/poster/"_L1};

/// The smallest of `widths` (ascending) at least `wanted`, else the largest.
template <std::size_t N>
int nearestWidth(const std::array<int, N>& widths, int wanted) {
    for (const int width : widths) {
        if (width >= wanted) {
            return width;
        }
    }
    return widths.back();
}

bool isBareImdbId(const QString& id) {
    if (id.size() < 3 || !id.startsWith("tt"_L1)) {
        return false;
    }
    return std::all_of(id.cbegin() + 2, id.cend(),
                       [](QChar character) { return character >= u'0' && character <= u'9'; });
}

QString metahubUrl(QLatin1StringView kind, const QString& id) {
    if (!isBareImdbId(id)) {
        return {};
    }
    return "https://images.metahub.space/"_L1 + kind + "/medium/"_L1 + id + "/img"_L1;
}

}  // namespace

QString cardArtworkUrl(const QString& url, int width) {
    if (url.startsWith(kTmdbBase)) {
        const QStringView rest = QStringView(url).sliced(kTmdbBase.size());
        const qsizetype slash = rest.indexOf(u'/');
        if (slash <= 0) {
            return url;
        }
        const QStringView size = rest.first(slash);
        // `original`, or a plain width such as `w342`; nothing else is resized.
        bool plainWidth = size.size() > 1 && size.front() == u'w';
        if (plainWidth) {
            // Only whether it reads as a number matters here.
            static_cast<void>(size.sliced(1).toInt(&plainWidth));
        }
        if (!plainWidth && size != kOriginal.first(kOriginal.size() - 1)) {
            return url;
        }
        return kTmdbBase + u'w' + QString::number(nearestWidth(kTmdbWidths, width)) +
               rest.sliced(slash);
    }
    for (const QLatin1StringView host : kMetahubPosterBases) {
        if (!url.startsWith(host)) {
            continue;
        }
        const QStringView rest = QStringView(url).sliced(host.size());
        const qsizetype slash = rest.indexOf(u'/');
        if (slash <= 0) {
            return url;
        }
        const QStringView tier = rest.first(slash);
        if (tier != "small"_L1 && tier != "medium"_L1 && tier != "large"_L1) {
            return url;
        }
        const int chosen = nearestWidth(kMetahubPosterWidths, width);
        const QLatin1StringView name = chosen <= 300 ? "small"_L1 : (chosen <= 500 ? "medium"_L1 : "large"_L1);
        return host + name + rest.sliced(slash);
    }
    return url;
}

QString logoArtworkUrl(const QString& url) {
    if (!url.startsWith(kTmdbBase) || !QStringView(url).sliced(kTmdbBase.size()).startsWith(kOriginal)) {
        return url;
    }
    return kTmdbBase + "w780/"_L1 + QStringView(url).sliced(kTmdbBase.size() + kOriginal.size());
}

QString metahubPosterUrl(const QString& id) {
    return metahubUrl("poster"_L1, id);
}

QString metahubLogoUrl(const QString& id) {
    return metahubUrl("logo"_L1, id);
}

}  // namespace halo::core
