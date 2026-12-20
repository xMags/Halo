#include "subtitles/TrackTitles.h"

#include <QRegularExpression>

namespace halo::core {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

/// A web address: anything after `www.`, or a name under one of the endings
/// release sites use. Only these endings, so a codec's dotted name
/// ("Dolby.Digital", "DD+5.1") is never taken for one.
const QRegularExpression& addressPattern() {
    static const QRegularExpression pattern(
        uR"((?<![\w.+])(?:https?://)?(?:)"
        uR"(www\d?\.[a-z0-9-]+(?:\.[a-z0-9-]+)+)"
        uR"(|(?:[a-z0-9](?:[a-z0-9-]*[a-z0-9])?\.)+)"
        uR"((?:com|net|org|info|biz|de|in|me|to|io|co|cc|ws|tv|ag|se|pw|ru|uk|eu|nl|li|is|la|st|cx|mx|ph|ms|xyz|site|online|club|vip|top|lol|fun|one|link|pro|app|cam|mov|live)))"
        uR"((?:/\S*)?(?![\w.]))"_s,
        QRegularExpression::CaseInsensitiveOption);
    return pattern;
}

/// What is left at either end once the address is gone: spaces, dashes,
/// bars and the like.
const QRegularExpression& edgePattern() {
    static const QRegularExpression pattern(
        uR"(^[\s\-\x{2013}\x{2014}|:~@\x{2022}\x{00B7}_,.]+|[\s\-\x{2013}\x{2014}|:~@\x{2022}\x{00B7}_,]+$)"_s);
    return pattern;
}

/// A pair of brackets with nothing in them.
const QRegularExpression& emptyBracketsPattern() {
    static const QRegularExpression pattern(uR"(\[\s*\]|\(\s*\)|\{\s*\})"_s);
    return pattern;
}

/// The rest of a title when brackets wrap all of it: "[DD+5.1]" is "DD+5.1".
QString unwrapped(const QString& text) {
    static constexpr struct {
        QChar open;
        QChar close;
    } kPairs[] = {{u'[', u']'}, {u'(', u')'}, {u'{', u'}'}};
    for (const auto& pair : kPairs) {
        if (text.size() < 2 || text.front() != pair.open || text.back() != pair.close) {
            continue;
        }
        // The first bracket must close at the end, not earlier: "[a] [b]" stays.
        int depth = 0;
        for (qsizetype index = 0; index < text.size(); ++index) {
            if (text.at(index) == pair.open) {
                ++depth;
            } else if (text.at(index) == pair.close && --depth == 0 && index != text.size() - 1) {
                return text;
            }
        }
        return text.mid(1, text.size() - 2).trimmed();
    }
    return text;
}

}  // namespace

QString cleanTrackTitle(const QString& title) {
    QString text = title;
    text.remove(addressPattern());
    if (text.size() == title.size()) {
        return title;
    }
    // Trimming and unwrapping can each uncover more for the other.
    for (QString before; before != text;) {
        before = text;
        text.remove(emptyBracketsPattern());
        text.remove(edgePattern());
        text = unwrapped(text.simplified());
    }
    return text;
}

}  // namespace halo::core
