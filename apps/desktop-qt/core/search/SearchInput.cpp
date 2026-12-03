#include "search/SearchInput.h"

#include <QList>
#include <QSet>
#include <QStringList>

#include <algorithm>
#include <optional>
#include <utility>
#include <vector>

namespace halo::core {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

QString reasonLocalFile() {
    return u"Files on this PC can't be opened from Search."_s;
}
QString reasonOtherScheme() {
    return u"This kind of link isn't supported."_s;
}
QString reasonTooLong() {
    return u"This link is too long."_s;
}
QString reasonCredentials() {
    return u"Links with a user name or password aren't supported."_s;
}
QString reasonInvalidLink() {
    return u"This link isn't valid."_s;
}
QString reasonMagnetV2() {
    return u"This magnet link uses the newer v2 format, which isn't supported."_s;
}
QString reasonMagnetInvalid() {
    return u"This magnet link has no valid info hash."_s;
}
QString reasonImdbOther() {
    return u"This IMDb link isn't a title or a person."_s;
}
QString reasonTvdbOther() {
    return u"This TVDB link isn't a film or a series."_s;
}
QString reasonVideoSite() {
    return u"YouTube and live TV links aren't supported."_s;
}

/// Schemes that are links although no `//` follows them. Anything else with
/// a colon in it (`Re:Zero`, `Dune: Part Two`) stays words to search.
const QSet<QString>& opaqueSchemes() {
    static const QSet<QString> schemes{u"magnet"_s,   u"file"_s,   u"data"_s,      u"javascript"_s,
                                       u"vbscript"_s, u"mailto"_s, u"about"_s,     u"blob"_s,
                                       u"urn"_s,      u"ed2k"_s,   u"acestream"_s, u"stremio"_s};
    return schemes;
}

SearchInput unsupported(const QString& reason) {
    SearchInput input;
    input.kind = SearchInput::Kind::Unsupported;
    input.reason = reason;
    return input;
}

char16_t unitAt(const QString& text, qsizetype index) {
    return text.at(index).unicode();
}

/// ASCII-only lower case: what these rules compare by, whatever the locale.
QString lowerAscii(const QString& text) {
    QString lowered = text;
    for (QChar& character : lowered) {
        if (character.unicode() >= u'A' && character.unicode() <= u'Z') {
            character = QChar(static_cast<char16_t>(character.unicode() + 32));
        }
    }
    return lowered;
}

bool equalsIgnoreCase(const QString& left, const QString& right) {
    return left.size() == right.size() && lowerAscii(left) == lowerAscii(right);
}

bool startsWithIgnoreCase(const QString& text, const QString& prefix) {
    return text.size() >= prefix.size() && equalsIgnoreCase(text.left(prefix.size()), prefix);
}

bool isDigit(char16_t unit) {
    return unit >= u'0' && unit <= u'9';
}

bool isAsciiLetter(char16_t unit) {
    return (unit >= u'a' && unit <= u'z') || (unit >= u'A' && unit <= u'Z');
}

bool allDigits(const QString& text) {
    return !text.isEmpty() &&
           std::ranges::all_of(text, [](QChar c) { return isDigit(c.unicode()); });
}

int hexValue(char16_t unit) {
    if (isDigit(unit)) {
        return unit - u'0';
    }
    const char16_t lower = (unit >= u'A' && unit <= u'Z') ? static_cast<char16_t>(unit + 32) : unit;
    if (lower >= u'a' && lower <= u'f') {
        return lower - u'a' + 10;
    }
    return -1;
}

/// `prefix` (two letters, any case) and 7 to 10 digits, as IMDb's ids are; lower case.
std::optional<QString> imdbStyleId(const QString& text, const QString& prefix) {
    if (!startsWithIgnoreCase(text, prefix)) {
        return std::nullopt;
    }
    const QString digits = text.mid(prefix.size());
    if (digits.size() < 7 || digits.size() > 10 || !allDigits(digits)) {
        return std::nullopt;
    }
    return prefix + digits;
}

void appendUtf8(std::vector<unsigned char>& bytes, char32_t point) {
    if (point < 0x80) {
        bytes.push_back(static_cast<unsigned char>(point));
    } else if (point < 0x800) {
        bytes.push_back(static_cast<unsigned char>(0xC0 | (point >> 6)));
        bytes.push_back(static_cast<unsigned char>(0x80 | (point & 0x3F)));
    } else if (point < 0x10000) {
        bytes.push_back(static_cast<unsigned char>(0xE0 | (point >> 12)));
        bytes.push_back(static_cast<unsigned char>(0x80 | ((point >> 6) & 0x3F)));
        bytes.push_back(static_cast<unsigned char>(0x80 | (point & 0x3F)));
    } else {
        bytes.push_back(static_cast<unsigned char>(0xF0 | (point >> 18)));
        bytes.push_back(static_cast<unsigned char>(0x80 | ((point >> 12) & 0x3F)));
        bytes.push_back(static_cast<unsigned char>(0x80 | ((point >> 6) & 0x3F)));
        bytes.push_back(static_cast<unsigned char>(0x80 | (point & 0x3F)));
    }
}

/// Strict UTF-8: anything malformed (overlong, surrogate, truncated) reads as
/// U+FFFD one byte at a time, so a hostile `%`-sequence cannot smuggle
/// anything through.
QString decodeUtf8(const std::vector<unsigned char>& bytes) {
    QString text;
    qsizetype index = 0;
    const qsizetype count = static_cast<qsizetype>(bytes.size());
    while (index < count) {
        const unsigned lead = bytes[static_cast<size_t>(index)];
        if (lead < 0x80) {
            text.append(QChar(static_cast<char16_t>(lead)));
            index += 1;
            continue;
        }
        qsizetype length = 0;
        char32_t point = 0;
        char32_t minimum = 0;
        if ((lead & 0xE0) == 0xC0) {
            length = 2;
            point = lead & 0x1F;
            minimum = 0x80;
        } else if ((lead & 0xF0) == 0xE0) {
            length = 3;
            point = lead & 0x0F;
            minimum = 0x800;
        } else if ((lead & 0xF8) == 0xF0) {
            length = 4;
            point = lead & 0x07;
            minimum = 0x10000;
        } else {
            text.append(QChar(0xFFFD));
            index += 1;
            continue;
        }
        bool valid = index + length <= count;
        for (qsizetype offset = 1; valid && offset < length; ++offset) {
            const unsigned next = bytes[static_cast<size_t>(index + offset)];
            if ((next & 0xC0) != 0x80) {
                valid = false;
                break;
            }
            point = (point << 6) | (next & 0x3F);
        }
        if (!valid || point < minimum || point > 0x10FFFF || (point >= 0xD800 && point <= 0xDFFF)) {
            text.append(QChar(0xFFFD));
            index += 1;
            continue;
        }
        text.append(QString::fromUcs4(&point, 1));
        index += length;
    }
    return text;
}

/// `%XX` as bytes of UTF-8 (and `+` as a space in a query value); the
/// characters already in the text are kept as they are.
QString percentDecoded(const QString& text, bool plusIsSpace) {
    std::vector<unsigned char> bytes;
    for (qsizetype index = 0; index < text.size(); ++index) {
        const char16_t unit = unitAt(text, index);
        if (unit == u'%' && index + 2 < text.size()) {
            const int high = hexValue(unitAt(text, index + 1));
            const int low = hexValue(unitAt(text, index + 2));
            if (high >= 0 && low >= 0) {
                bytes.push_back(static_cast<unsigned char>((high << 4) | low));
                index += 2;
                continue;
            }
        }
        if (unit == u'+' && plusIsSpace) {
            bytes.push_back(0x20);
            continue;
        }
        char32_t point = unit;
        const char16_t nextUnit = index + 1 < text.size() ? unitAt(text, index + 1) : u'\0';
        if (unit >= 0xD800 && unit <= 0xDBFF && nextUnit >= 0xDC00 && nextUnit <= 0xDFFF) {
            point = 0x10000 + ((static_cast<char32_t>(unit) - 0xD800) << 10) + (nextUnit - 0xDC00);
            index += 1;
        } else if (unit >= 0xD800 && unit <= 0xDFFF) {
            point = 0xFFFD;
        }
        appendUtf8(bytes, point);
    }
    return decodeUtf8(bytes);
}

/// Control characters, and the direction overrides that could make a name
/// read as something it is not.
bool isHiddenCharacter(char16_t code) {
    return code < 0x20 || (code >= 0x7F && code <= 0x9F) || (code >= 0x202A && code <= 0x202E) ||
           (code >= 0x2066 && code <= 0x2069) || code == 0x200E || code == 0x200F;
}

bool isSpaceUnit(char16_t code) {
    return code == 0x20 || code == 0xA0 || code == 0x3000 || (code >= 0x2000 && code <= 0x200B);
}

/// What may be shown of a name taken from a link: no hidden characters, no
/// surrounding space, and at most `limit` UTF-16 units without cutting a
/// surrogate pair in half.
QString displayable(const QString& text, qsizetype limit) {
    QString shown;
    for (qsizetype index = 0; index < text.size(); ++index) {
        if (!isHiddenCharacter(unitAt(text, index))) {
            shown.append(text.at(index));
        }
    }
    qsizetype first = 0;
    while (first < shown.size() && isSpaceUnit(unitAt(shown, first))) {
        ++first;
    }
    qsizetype last = shown.size();
    while (last > first && isSpaceUnit(unitAt(shown, last - 1))) {
        --last;
    }
    shown = shown.mid(first, last - first);
    if (shown.size() > limit) {
        qsizetype length = limit;
        if (length > 0) {
            const char16_t end = unitAt(shown, length - 1);
            if (end >= 0xD800 && end <= 0xDBFF) {
                length -= 1;
            }
        }
        shown = shown.left(length);
        while (!shown.isEmpty() && isSpaceUnit(unitAt(shown, shown.size() - 1))) {
            shown.chop(1);
        }
    }
    return shown;
}

bool isDrivePath(const QString& text) {
    return text.size() >= 3 && isAsciiLetter(unitAt(text, 0)) && unitAt(text, 1) == u':' &&
           (unitAt(text, 2) == u'\\' || unitAt(text, 2) == u'/');
}

bool isUncPath(const QString& text) {
    return text.startsWith(u"\\\\"_s) || text.startsWith(u"//"_s);
}

/// The scheme, lower case, when `text` is a link: a valid scheme of two or
/// more characters followed by `//`, or an opaque scheme.
std::optional<QString> linkScheme(const QString& text) {
    const qsizetype colon = text.indexOf(u':');
    if (colon < 2 || !isAsciiLetter(unitAt(text, 0))) {
        return std::nullopt;
    }
    for (qsizetype index = 1; index < colon; ++index) {
        const char16_t unit = unitAt(text, index);
        if (!isAsciiLetter(unit) && !isDigit(unit) && unit != u'+' && unit != u'-' &&
            unit != u'.') {
            return std::nullopt;
        }
    }
    const QString scheme = lowerAscii(text.left(colon));
    if (text.mid(colon + 1).startsWith(u"//"_s)) {
        return scheme;
    }
    return opaqueSchemes().contains(scheme) ? std::optional(scheme) : std::nullopt;
}

QStringList pathSegments(const QString& path) {
    return path.split(u'/', Qt::SkipEmptyParts);
}

/// `key=value` pairs of a query, keys in lower case, values left encoded.
QList<std::pair<QString, QString>> queryPairs(const QString& query) {
    QList<std::pair<QString, QString>> pairs;
    for (const QString& part : query.split(u'&')) {
        const qsizetype equals = part.indexOf(u'=');
        if (equals >= 0) {
            pairs.append({lowerAscii(part.left(equals)), part.mid(equals + 1)});
        }
    }
    return pairs;
}

bool hostIsOrUnder(const QString& host, const QString& domain) {
    return host == domain || (host.size() > domain.size() && host.endsWith(domain) &&
                              host.at(host.size() - domain.size() - 1) == u'.');
}

/// RFC 4648 base32 (A to Z, 2 to 7), any case, 32 characters: 20 bytes, as hex.
std::optional<QString> base32ToHex(const QString& text) {
    if (text.size() != 32) {
        return std::nullopt;
    }
    QString hex;
    unsigned buffer = 0;
    int bits = 0;
    for (const QChar character : text) {
        const char16_t unit = character.unicode();
        const char16_t lower =
            (unit >= u'A' && unit <= u'Z') ? static_cast<char16_t>(unit + 32) : unit;
        unsigned digit = 0;
        if (lower >= u'a' && lower <= u'z') {
            digit = lower - u'a';
        } else if (lower >= u'2' && lower <= u'7') {
            digit = lower - u'2' + 26;
        } else {
            return std::nullopt;
        }
        buffer = ((buffer << 5) | digit) & 0xFFFFF;
        bits += 5;
        while (bits >= 4) {
            bits -= 4;
            hex.append(QString::number((buffer >> bits) & 0xF, 16));
        }
    }
    return hex;
}

/// 40 hex characters or 32 base32 ones, as lower-case hex.
std::optional<QString> normalizedInfoHash(const QString& text) {
    if (text.size() == 40) {
        const bool hex =
            std::ranges::all_of(text, [](QChar c) { return hexValue(c.unicode()) >= 0; });
        return hex ? std::optional(lowerAscii(text)) : std::nullopt;
    }
    return base32ToHex(text);
}

bool isMagnetTopicKey(const QString& key) {
    return key == u"xt"_s || (key.startsWith(u"xt."_s) && allDigits(key.mid(3)));
}

SearchInput classifyMagnet(const QString& text) {
    const QString prefix = u"magnet:?"_s;
    if (!startsWithIgnoreCase(text, prefix)) {
        return unsupported(reasonMagnetInvalid());
    }
    QString query = text.mid(prefix.size());
    const qsizetype fragment = query.indexOf(u'#');
    if (fragment >= 0) {
        query = query.left(fragment);
    }
    QStringList hashes;
    bool invalidHash = false;
    bool sawV2 = false;
    std::optional<QString> name;
    for (const auto& [key, value] : queryPairs(query)) {
        if (isMagnetTopicKey(key)) {
            const QString topic = percentDecoded(value, false);
            if (startsWithIgnoreCase(topic, u"urn:btih:"_s)) {
                const std::optional<QString> hash = normalizedInfoHash(topic.mid(9));
                if (!hash.has_value()) {
                    invalidHash = true;
                } else if (!hashes.contains(*hash)) {
                    hashes.append(*hash);
                }
            } else if (startsWithIgnoreCase(topic, u"urn:btmh:"_s)) {
                sawV2 = true;
            }
        } else if (key == u"dn"_s && !name.has_value()) {
            name = displayable(percentDecoded(value, true), kSearchMagnetNameMaxLength);
        }
        // `tr` and every other key are dropped: no tracker is ever kept.
    }
    if (!invalidHash && hashes.size() == 1) {
        SearchInput input;
        input.kind = SearchInput::Kind::Magnet;
        input.infoHash = hashes.first();
        input.displayName = name.value_or(QString());
        return input;
    }
    if (!invalidHash && hashes.isEmpty() && sawV2) {
        return unsupported(reasonMagnetV2());
    }
    return unsupported(reasonMagnetInvalid());
}

SearchInput classifyImdb(QStringList segments) {
    // IMDb's localised pages put the language first: `/fr/title/tt...`.
    if (segments.size() > 2 && (segments.at(0).size() == 2 ||
                                (segments.at(0).size() == 5 && segments.at(0).at(2) == u'-'))) {
        segments.removeFirst();
    }
    if (segments.size() >= 2 && equalsIgnoreCase(segments.at(0), u"title"_s)) {
        if (const auto id = imdbStyleId(segments.at(1), u"tt"_s)) {
            SearchInput input;
            input.kind = SearchInput::Kind::ImdbTitle;
            input.imdbId = *id;
            return input;
        }
    }
    if (segments.size() >= 2 && equalsIgnoreCase(segments.at(0), u"name"_s)) {
        if (const auto id = imdbStyleId(segments.at(1), u"nm"_s)) {
            SearchInput input;
            input.kind = SearchInput::Kind::ImdbPerson;
            input.personId = *id;
            return input;
        }
    }
    return unsupported(reasonImdbOther());
}

SearchInput classifyTvdb(const QStringList& segments, const QString& query) {
    const QString first = segments.value(0);
    const QString second = segments.value(1);
    const QString third = segments.value(2);
    if (segments.size() >= 3 && equalsIgnoreCase(first, u"dereferrer"_s) &&
        (equalsIgnoreCase(second, u"series"_s) || equalsIgnoreCase(second, u"movie"_s)) &&
        allDigits(third) && third.size() <= 10) {
        SearchInput input;
        input.kind = SearchInput::Kind::TvdbNumeric;
        input.tvdbId = third;
        input.tvdbKind = lowerAscii(second);
        return input;
    }
    if (segments.size() >= 2 &&
        (equalsIgnoreCase(first, u"series"_s) || equalsIgnoreCase(first, u"movies"_s))) {
        SearchInput input;
        input.kind = SearchInput::Kind::TvdbSlug;
        input.tvdbKind = equalsIgnoreCase(first, u"series"_s) ? u"series"_s : u"movie"_s;
        input.displayName = displayable(percentDecoded(second, false), kSearchMagnetNameMaxLength);
        return input;
    }
    if (segments.isEmpty() || (segments.size() == 1 && equalsIgnoreCase(first, u"index.php"_s))) {
        bool seriesTab = false;
        std::optional<QString> id;
        for (const auto& [key, value] : queryPairs(query)) {
            if (key == u"tab"_s && equalsIgnoreCase(value, u"series"_s)) {
                seriesTab = true;
            }
            if (key == u"id"_s && allDigits(value) && value.size() <= 10) {
                id = value;
            }
        }
        if (seriesTab && id.has_value()) {
            SearchInput input;
            input.kind = SearchInput::Kind::TvdbNumeric;
            input.tvdbId = *id;
            input.tvdbKind = u"series"_s;
            return input;
        }
    }
    return unsupported(reasonTvdbOther());
}

/// What the player calls a pasted link: its file name, else its host.
QString webLinkTitle(const QStringList& segments, const QString& host) {
    if (!segments.isEmpty()) {
        const QString name =
            displayable(percentDecoded(segments.last(), false), kSearchWebLinkTitleMaxLength);
        if (!name.isEmpty()) {
            return name;
        }
    }
    return host;
}

std::optional<QString> hostOf(const QString& authority) {
    QString host = authority;
    QString port;
    if (authority.startsWith(u'[')) {
        const qsizetype close = authority.indexOf(u']');
        if (close < 0) {
            return std::nullopt;
        }
        host = authority.left(close + 1);
        const QString rest = authority.mid(close + 1);
        if (!rest.isEmpty()) {
            if (rest.at(0) != u':') {
                return std::nullopt;
            }
            port = rest.mid(1);
        }
        for (qsizetype index = 1; index < host.size() - 1; ++index) {
            const char16_t unit = unitAt(host, index);
            if (hexValue(unit) < 0 && unit != u':' && unit != u'.') {
                return std::nullopt;
            }
        }
        if (host.size() <= 2) {
            return std::nullopt;
        }
    } else {
        const qsizetype colon = authority.lastIndexOf(u':');
        if (colon >= 0) {
            host = authority.left(colon);
            port = authority.mid(colon + 1);
        }
        for (const QChar character : host) {
            const char16_t unit = character.unicode();
            if (!isAsciiLetter(unit) && !isDigit(unit) && unit != u'-' && unit != u'.' &&
                unit != u'_' && unit < 0x80) {
                return std::nullopt;
            }
        }
    }
    if (!port.isEmpty()) {
        if (port.size() > 5 || !allDigits(port)) {
            return std::nullopt;
        }
        const int number = port.toInt();
        if (number == 0 || number > 65535) {
            return std::nullopt;
        }
    }
    QString lower = lowerAscii(host);
    if (lower.endsWith(u'.')) {
        lower.chop(1);
    }
    if (lower.isEmpty() || lower.startsWith(u'.')) {
        return std::nullopt;
    }
    return lower;
}

SearchInput classifyWeb(const QString& text, qsizetype schemeLength) {
    if (text.size() > kSearchWebLinkMaxLength) {
        return unsupported(reasonTooLong());
    }
    for (qsizetype index = 0; index < text.size(); ++index) {
        const char16_t code = unitAt(text, index);
        // White space, control characters and backslashes have no place in a
        // link, and different parsers read them differently.
        if (code <= 0x20 || isHiddenCharacter(code) || isSpaceUnit(code) || code == u'\\') {
            return unsupported(reasonInvalidLink());
        }
    }
    QString rest = text.mid(schemeLength + 1);
    if (!rest.startsWith(u"//"_s)) {
        return unsupported(reasonInvalidLink());
    }
    rest = rest.mid(2);
    qsizetype authorityEnd = -1;
    for (qsizetype index = 0; index < rest.size(); ++index) {
        const char16_t unit = unitAt(rest, index);
        if (unit == u'/' || unit == u'?' || unit == u'#') {
            authorityEnd = index;
            break;
        }
    }
    const qsizetype end = authorityEnd < 0 ? rest.size() : authorityEnd;
    const QString authority = rest.left(end);
    if (authority.contains(u'@')) {
        return unsupported(reasonCredentials());
    }
    const std::optional<QString> host = hostOf(authority);
    if (!host.has_value()) {
        return unsupported(reasonInvalidLink());
    }
    QString tail = rest.mid(end);
    const qsizetype fragment = tail.indexOf(u'#');
    if (fragment >= 0) {
        tail = tail.left(fragment);
    }
    QString query;
    const qsizetype question = tail.indexOf(u'?');
    if (question >= 0) {
        query = tail.mid(question + 1);
        tail = tail.left(question);
    }
    const QStringList segments = pathSegments(tail);
    for (const QString& site : {u"youtube.com"_s, u"youtu.be"_s, u"twitch.tv"_s}) {
        if (hostIsOrUnder(*host, site)) {
            return unsupported(reasonVideoSite());
        }
    }
    if (*host == u"imdb.com"_s || *host == u"www.imdb.com"_s || *host == u"m.imdb.com"_s) {
        return classifyImdb(segments);
    }
    if (hostIsOrUnder(*host, u"imdb.com"_s)) {
        return unsupported(reasonImdbOther());
    }
    if (*host == u"thetvdb.com"_s || *host == u"www.thetvdb.com"_s) {
        return classifyTvdb(segments, query);
    }
    SearchInput input;
    input.kind = SearchInput::Kind::WebLink;
    input.url = text;
    input.host = *host;
    input.displayName = webLinkTitle(segments, *host);
    return input;
}

}  // namespace

QString searchInputKindName(SearchInput::Kind kind) {
    switch (kind) {
    case SearchInput::Kind::Text:
        return u"text"_s;
    case SearchInput::Kind::ImdbTitle:
        return u"imdbTitle"_s;
    case SearchInput::Kind::ImdbPerson:
        return u"imdbPerson"_s;
    case SearchInput::Kind::TvdbNumeric:
        return u"tvdbNumeric"_s;
    case SearchInput::Kind::TvdbSlug:
        return u"tvdbSlug"_s;
    case SearchInput::Kind::Magnet:
        return u"magnet"_s;
    case SearchInput::Kind::WebLink:
        return u"webLink"_s;
    case SearchInput::Kind::Unsupported:
        return u"unsupported"_s;
    }
    return u"text"_s;
}

SearchInput classifySearchInput(const QString& trimmed) {
    if (trimmed.isEmpty()) {
        return {};
    }
    if (const auto id = imdbStyleId(trimmed, u"tt"_s)) {
        SearchInput input;
        input.kind = SearchInput::Kind::ImdbTitle;
        input.imdbId = *id;
        return input;
    }
    if (isDrivePath(trimmed) || isUncPath(trimmed)) {
        return unsupported(reasonLocalFile());
    }
    const std::optional<QString> scheme = linkScheme(trimmed);
    if (!scheme.has_value()) {
        return {};
    }
    if (*scheme == u"magnet"_s) {
        return classifyMagnet(trimmed);
    }
    if (*scheme == u"http"_s || *scheme == u"https"_s) {
        return classifyWeb(trimmed, scheme->size());
    }
    if (*scheme == u"file"_s) {
        return unsupported(reasonLocalFile());
    }
    return unsupported(reasonOtherScheme());
}

}  // namespace halo::core
