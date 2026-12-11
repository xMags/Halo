#include "downloads/Naming.h"

#include <QFileInfo>
#include <QRegularExpression>
#include <QUrl>
#include <QStringList>

#include <algorithm>

namespace halo::core::downloads {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

const QStringList& videoExtensions() {
    static const QStringList list{u"mp4"_s, u"mkv"_s, u"webm"_s, u"avi"_s,
                                  u"m4v"_s, u"mov"_s, u"ts"_s};
    return list;
}

bool isAsciiAlphanumeric(QChar character) {
    const char16_t code = character.unicode();
    return (code >= u'0' && code <= u'9') || (code >= u'a' && code <= u'z') ||
           (code >= u'A' && code <= u'Z');
}

/// The first `count` Unicode characters (not UTF-16 units).
QString firstCharacters(const QString& text, int count) {
    qsizetype end = 0;
    for (int taken = 0; taken < count && end < text.size(); ++taken) {
        end += text.at(end).isHighSurrogate() && end + 1 < text.size() ? 2 : 1;
    }
    return text.left(end);
}

int characterCount(const QString& text) {
    return static_cast<int>(text.toUcs4().size());
}

QString trimFolderEnd(const QString& value) {
    qsizetype end = value.size();
    while (end > 0 && (value.at(end - 1) == u' ' || value.at(end - 1) == u'.')) {
        --end;
    }
    return value.left(end);
}

}  // namespace

bool isSafeFileName(const QString& name) {
    return !name.isEmpty() && name != u"."_s && name != u".."_s && !name.contains(u'/') &&
           !name.contains(u'\\') && !name.contains(u':');
}

QString downloadFileName(const QString& releaseName, const QString& videoId,
                         const QString& sourceFingerprint, const QString& accountKey, int attempt) {
    const QString raw = releaseName.isEmpty() ? videoId : releaseName;
    const qsizetype separator = std::max(raw.lastIndexOf(u'/'), raw.lastIndexOf(u'\\'));
    const QString leaf = separator < 0 ? raw : raw.mid(separator + 1);
    QString cleaned;
    cleaned.reserve(leaf.size());
    for (const QChar character : leaf) {
        const bool keep = isAsciiAlphanumeric(character) || character == u'.' ||
                          character == u'-' || character == u'_';
        cleaned.append(keep ? character : QChar(u'_'));
    }
    // Trimmed of dots at both ends.
    qsizetype begin = 0;
    qsizetype end = cleaned.size();
    while (begin < end && cleaned.at(begin) == u'.') {
        ++begin;
    }
    while (end > begin && cleaned.at(end - 1) == u'.') {
        --end;
    }
    cleaned = cleaned.mid(begin, end - begin);
    if (cleaned.isEmpty()) {
        cleaned = u"video"_s;
    }
    // A path's extension is what follows its last dot, unless that dot starts the name.
    const qsizetype dot = cleaned.lastIndexOf(u'.');
    QString extension = dot > 0 ? cleaned.mid(dot + 1).toLower() : QString();
    QString stem = dot > 0 ? cleaned.left(dot) : cleaned;
    if (!videoExtensions().contains(extension)) {
        extension = u"mkv"_s;
    }
    if (stem.isEmpty()) {
        stem = u"video"_s;
    }
    stem = firstCharacters(stem, kMaxStemChars);
    const QString source = sourceFingerprint.left(12);
    const QString account = accountKey.left(8);
    if (attempt > 1) {
        return u"%1-%2-%3-%4.%5"_s.arg(stem, source, account).arg(attempt).arg(extension);
    }
    return u"%1-%2-%3.%4"_s.arg(stem, source, account, extension);
}

QString safeLanguage(const QString& language) {
    QString cleaned;
    for (const QChar character : language) {
        if (cleaned.size() >= kMaxLanguageChars) {
            break;
        }
        const bool keep = isAsciiAlphanumeric(character) || character == u'-' || character == u'_';
        cleaned.append(keep ? character : QChar(u'_'));
    }
    return cleaned.isEmpty() ? u"und"_s : cleaned;
}

QString downloadFolderName(const QString& title) {
    QString name;
    name.reserve(title.size());
    for (const QChar character : title) {
        // Tabs and line breaks are spaces between words; other control
        // characters are dropped.
        if (character.isSpace()) {
            name.append(u' ');
            continue;
        }
        if (character.category() == QChar::Other_Control) {
            continue;
        }
        switch (character.unicode()) {
        // `Spider-Man: No Way Home` reads as `Spider-Man - No Way Home`.
        case u':':
            name.append(u" -"_s);
            break;
        case u'<':
        case u'>':
        case u'"':
        case u'/':
        case u'\\':
        case u'|':
        case u'?':
        case u'*':
            name.append(u' ');
            break;
        default:
            name.append(character);
            break;
        }
    }
    // One space between words, none at either end, and no trailing dot, which
    // Windows would silently drop and so make another folder.
    QString collapsed;
    for (const QChar character : name) {
        if (character == u' ' && (collapsed.isEmpty() || collapsed.endsWith(u' '))) {
            continue;
        }
        collapsed.append(character);
    }
    collapsed = trimFolderEnd(collapsed);
    if (characterCount(collapsed) > kMaxFolderChars) {
        collapsed = trimFolderEnd(firstCharacters(collapsed, kMaxFolderChars));
    }
    if (collapsed.isEmpty()) {
        return u"Video"_s;
    }
    // CON, PRN, AUX, NUL, COM1-9 and LPT1-9 name devices, with or without an
    // extension, so `Con` or `Nul.2019` cannot be folders.
    const QString device = collapsed.section(u'.', 0, 0).toLower();
    const bool numbered = device.size() == 4 &&
                          (device.startsWith(u"com"_s) || device.startsWith(u"lpt"_s)) &&
                          device.at(3) >= u'1' && device.at(3) <= u'9';
    if (numbered || device == u"con"_s || device == u"prn"_s || device == u"aux"_s ||
        device == u"nul"_s) {
        collapsed.append(u'_');
    }
    return collapsed;
}

QString subtitleExtension(const QString& url) {
    const qsizetype cut = url.indexOf(QRegularExpression(u"[?#]"_s));
    const QString path = cut < 0 ? url : url.left(cut);
    const qsizetype slash = path.lastIndexOf(u'/');
    const QString leaf = slash < 0 ? path : path.mid(slash + 1);
    const qsizetype dot = leaf.lastIndexOf(u'.');
    const QString extension = dot > 0 ? leaf.mid(dot + 1).toLower() : QString();
    for (const QString& known : {u"srt"_s, u"vtt"_s, u"ass"_s, u"ssa"_s}) {
        if (extension == known) {
            return known;
        }
    }
    return u"srt"_s;
}

QString posterSidecarPath(const QString& videoPath) {
    const QFileInfo info(videoPath);
    return info.path() + u'/' + info.completeBaseName() + u".poster.jpg"_s;
}

QString sidecarPath(const QString& videoPath, SidecarKind kind) {
    const QFileInfo info(videoPath);
    return info.path() + u'/' + info.completeBaseName() +
           (kind == SidecarKind::Logo ? u"-clearlogo.png"_s : u"-fanart.jpg"_s);
}

bool isSidecarSourceUrl(const QString& url) {
    if (url.isEmpty() || url.size() > 4096) {
        return false;
    }
    const QUrl parsed(url, QUrl::StrictMode);
    return parsed.isValid() && parsed.scheme() == u"https"_s && !parsed.host().isEmpty();
}

}  // namespace halo::core::downloads
