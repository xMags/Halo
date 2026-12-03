#include "downloads/Containment.h"

#include <QDir>
#include <QFileInfo>

#include <optional>

namespace halo::core::downloads {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

bool isSeparator(QChar character) {
    return character == u'/' || character == u'\\';
}

/// The comparable parts of an absolute path: the drive, share or `/` first,
/// then each normal component, lowercased, with `.` dropped and `..` applied.
/// Nothing for a relative path, or one whose `..` climbs above its root.
std::optional<QStringList> lexicalComponents(const QString& path) {
    QStringList parts;
    qsizetype at = 0;
    const auto next = [&](qsizetype from) {
        qsizetype end = from;
        while (end < path.size() && !isSeparator(path.at(end))) {
            ++end;
        }
        return end;
    };
    const auto startsWith = [&](const QString& prefix) {
        return path.mid(0, prefix.size()).compare(prefix, Qt::CaseInsensitive) == 0;
    };
    if (startsWith(u"\\\\?\\UNC\\"_s) ||
        (path.startsWith(u"\\\\"_s) && !startsWith(u"\\\\?\\"_s) && !startsWith(u"\\\\.\\"_s))) {
        // A share: \\server\share
        at = startsWith(u"\\\\?\\UNC\\"_s) ? 8 : 2;
        const qsizetype serverEnd = next(at);
        const QString server = path.mid(at, serverEnd - at);
        if (serverEnd >= path.size() || server.isEmpty()) {
            return std::nullopt;
        }
        const qsizetype shareEnd = next(serverEnd + 1);
        const QString share = path.mid(serverEnd + 1, shareEnd - serverEnd - 1);
        if (share.isEmpty()) {
            return std::nullopt;
        }
        parts.append(u"\\\\"_s + server.toLower() + u'\\' + share.toLower());
        at = shareEnd;
    } else {
        if (startsWith(u"\\\\?\\"_s)) {
            at = 4;
        }
        if (path.size() >= at + 3 && path.at(at).isLetter() && path.at(at + 1) == u':' &&
            isSeparator(path.at(at + 2))) {
            parts.append(QString(path.at(at).toLower()) + u':');
            at += 3;
        } else if (at == 0 && !path.isEmpty() && path.at(0) == u'/') {
            parts.append(u"/"_s);
            at = 1;
        } else {
            return std::nullopt;
        }
    }
    while (at < path.size()) {
        const qsizetype end = next(at);
        const QString part = path.mid(at, end - at);
        at = end + 1;
        if (part.isEmpty() || part == u"."_s) {
            continue;
        }
        if (part == u".."_s) {
            // Never climb above the drive or share itself.
            if (parts.size() <= 1) {
                return std::nullopt;
            }
            parts.removeLast();
            continue;
        }
        parts.append(part.toLower());
    }
    return parts;
}

}  // namespace

bool samePath(const QString& left, const QString& right) {
    const auto a = lexicalComponents(left);
    const auto b = lexicalComponents(right);
    return a.has_value() && b.has_value() && *a == *b;
}

bool isWithinApprovedRoot(const QString& candidate, const QStringList& roots) {
    const auto target = lexicalComponents(candidate);
    if (!target.has_value()) {
        return false;
    }
    for (const QString& root : roots) {
        const auto prefix = lexicalComponents(root);
        if (!prefix.has_value() || prefix->size() > target->size()) {
            continue;
        }
        if (target->mid(0, prefix->size()) == *prefix) {
            return true;
        }
    }
    return false;
}

QString stripVerbatim(const QString& path) {
    if (path.startsWith(u"\\\\?\\UNC\\"_s)) {
        return u"\\\\"_s + path.mid(8);
    }
    if (path.startsWith(u"\\\\?\\"_s)) {
        return path.mid(4);
    }
    return path;
}

QString realPath(const QString& path) {
    const QString canonical = QFileInfo(path).canonicalFilePath();
    return canonical.isEmpty() ? QString() : stripVerbatim(QDir::toNativeSeparators(canonical));
}

QStringList resolveRoots(const QStringList& roots) {
    QStringList resolved;
    for (const QString& root : roots) {
        resolved.append(root);
        if (const QString real = realPath(root); !real.isEmpty()) {
            resolved.append(real);
        }
    }
    return resolved;
}

bool isContained(const QString& path, const QStringList& resolvedRoots) {
    if (!isWithinApprovedRoot(path, resolvedRoots)) {
        return false;
    }
    const QFileInfo info(path);
    if (info.isSymLink() || info.isJunction()) {
        return false;
    }
    // The file is usually already gone. Judge it by the folder that would
    // hold it, so a linked parent is still caught.
    QString effective = realPath(path);
    if (effective.isEmpty()) {
        const QString parent = realPath(info.absolutePath());
        if (!parent.isEmpty()) {
            effective = parent + QDir::separator() + info.fileName();
        }
    }
    return effective.isEmpty() || isWithinApprovedRoot(effective, resolvedRoots);
}

}  // namespace halo::core::downloads
