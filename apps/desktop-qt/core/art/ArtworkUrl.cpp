#include "art/ArtworkUrl.h"

#include <QLatin1StringView>

#include <algorithm>

namespace halo::core {

namespace {

using Qt::Literals::StringLiterals::operator""_L1;

constexpr QLatin1StringView kTmdbBase = "https://image.tmdb.org/t/p/"_L1;
constexpr QLatin1StringView kOriginal = "original/"_L1;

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
    if (!url.startsWith(kTmdbBase) ||
        !QStringView(url).sliced(kTmdbBase.size()).startsWith(kOriginal)) {
        return url;
    }
    return kTmdbBase + u'w' + QString::number(width) + u'/' +
           QStringView(url).sliced(kTmdbBase.size() + kOriginal.size());
}

QString metahubPosterUrl(const QString& id) {
    return metahubUrl("poster"_L1, id);
}

QString metahubLogoUrl(const QString& id) {
    return metahubUrl("logo"_L1, id);
}

}  // namespace halo::core
