#include "diagnostics/CrashLog.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTimeZone>

#include <utility>

namespace halo::core {

namespace {

using Qt::Literals::StringLiterals::operator""_s;

}  // namespace

CrashLog::CrashLog(QString directory)
    : directory_(std::move(directory)),
      path_(QDir(directory_).filePath(u"crash.log"_s)),
      oldPath_(QDir(directory_).filePath(u"crash.old.log"_s)) {}

QString CrashLog::utcTimestamp(const QDateTime& moment) {
    return moment.toUTC().toString(u"yyyy-MM-dd'T'HH:mm:ss'Z'"_s);
}

void CrashLog::record(const QString& message) const {
    if (!QDir().mkpath(directory_)) {
        return;
    }
    if (QFileInfo(path_).size() >= kRotateAtBytes) {
        // Copied aside and emptied in place, not renamed: the crash filter
        // holds this file open for the whole run, appending, and its lines
        // must keep landing here rather than in the old log, or in a deleted
        // one after a second turn. Replaces the previous old log; a failed
        // copy only means this file keeps growing until the next try.
        QFile::remove(oldPath_);
        if (QFile::copy(path_, oldPath_)) {
            QFile::resize(path_, 0);
        }
    }
    QString flat = message;
    flat.replace(u'\r', u' ').replace(u'\n', u' ');
    // One write per line keeps lines from different threads whole.
    const QByteArray line =
        (utcTimestamp(QDateTime::currentDateTimeUtc()) + u' ' + flat + u'\n').toUtf8();
    QFile file(path_);
    if (file.open(QIODevice::WriteOnly | QIODevice::Append)) {
        file.write(line);
    }
}

}  // namespace halo::core
