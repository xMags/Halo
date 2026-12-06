#include "rules/ActionEntries.h"

#include <QRegularExpression>

namespace halo::core {

namespace {

// `\b` and `\w` stay ASCII-only, as in the TypeScript rule: no Unicode
// property option is set. `.` becomes an explicit class because JavaScript's
// dot also excludes the two Unicode line separators.
const QRegularExpression& actionId() {
    static const QRegularExpression pattern(QStringLiteral("^dl[a-z]+\\z"));
    return pattern;
}

const QRegularExpression& actionText() {
    static const QRegularExpression pattern(
        QStringLiteral(
            "\\x{1F5D1}|\\b(?:delete|remove|clear|wipe|erase|purge)\\b[^\\n\\r\\x{2028}\\x{2029}]{"
            "0,40}?"
            "\\b(?:all|files?|everything|watchlist|library|downloads?|torrents?|cache)\\b"),
        QRegularExpression::CaseInsensitiveOption);
    return pattern;
}

const QRegularExpression& actionUrl() {
    static const QRegularExpression pattern(
        QStringLiteral(
            "(?:delete|remove|clear|wipe|erase|purge)[_-]?(?:all|watchlist|files|everything)"),
        QRegularExpression::CaseInsensitiveOption);
    return pattern;
}

bool readsAsAction(const std::optional<QString>& text) {
    return text.has_value() && actionText().match(*text).hasMatch();
}

}  // namespace

bool isActionEntry(const QString& id, const std::optional<QString>& name) {
    return actionId().match(id).hasMatch() || readsAsAction(name);
}

bool isActionStream(const std::optional<QString>& url, const std::optional<QString>& name,
                    const std::optional<QString>& title,
                    const std::optional<QString>& description) {
    if (url.has_value() && !url->isEmpty() && actionUrl().match(*url).hasMatch()) {
        return true;
    }
    return readsAsAction(name) || readsAsAction(title) || readsAsAction(description);
}

}  // namespace halo::core
