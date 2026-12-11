#include "downloads/DownloadAttention.h"

#include <QStringView>

#include <algorithm>

namespace halo::core::downloads {

using Qt::Literals::StringLiterals::operator""_s;

namespace {

struct Tally {
    qsizetype count = 0;
    quint64 completed = 0;
    quint64 total = 0;
    bool unknownSize = false;

    void add(const Record& record) {
        ++count;
        if (record.totalBytes == 0) {
            unknownSize = true;
            return;
        }
        total += record.totalBytes;
        completed += std::min(record.downloadedBytes, record.totalBytes);
    }
};

TaskbarProgress fromTally(const Tally& tally, TaskbarState state) {
    if (tally.unknownSize || tally.total == 0) {
        // A paused or failed bar with no value would read as nothing; it
        // shows full in its colour instead.
        if (state != TaskbarState::Normal) {
            return {state, 1, 1};
        }
        return {TaskbarState::Indeterminate, 0, 0};
    }
    return {state, tally.completed, tally.total};
}

QString escapeXml(QStringView text) {
    QString escaped;
    escaped.reserve(text.size());
    for (const QChar character : text) {
        switch (character.unicode()) {
        case u'&':
            escaped += u"&amp;"_s;
            break;
        case u'<':
            escaped += u"&lt;"_s;
            break;
        case u'>':
            escaped += u"&gt;"_s;
            break;
        case u'"':
            escaped += u"&quot;"_s;
            break;
        case u'\'':
            escaped += u"&apos;"_s;
            break;
        default:
            // Control characters other than tab are not allowed in XML.
            if (character.unicode() >= 0x20 || character == u'\t') {
                escaped += character;
            }
            break;
        }
    }
    return escaped;
}

bool unreserved(QChar character) {
    const char16_t unit = character.unicode();
    return (unit >= u'A' && unit <= u'Z') || (unit >= u'a' && unit <= u'z') ||
           (unit >= u'0' && unit <= u'9') || unit == u'-' || unit == u'_' || unit == u'.' ||
           unit == u'~';
}

/// Each UTF-16 unit as %XXXX: job ids are ASCII, and this only has to
/// round-trip through `parseToastArguments`.
QString percentEncode(QStringView text) {
    static constexpr char16_t kHex[] = u"0123456789ABCDEF";
    QString encoded;
    for (const QChar character : text) {
        if (unreserved(character)) {
            encoded += character;
            continue;
        }
        const unsigned value = character.unicode();
        encoded += u'%';
        for (int shift = 12; shift >= 0; shift -= 4) {
            encoded += QChar(kHex[(value >> shift) & 0xFU]);
        }
    }
    return encoded;
}

std::optional<QString> percentDecode(QStringView text) {
    QString decoded;
    for (qsizetype index = 0; index < text.size(); ++index) {
        if (text[index] != u'%') {
            if (!unreserved(text[index])) {
                return std::nullopt;
            }
            decoded += text[index];
            continue;
        }
        if (index + 4 >= text.size()) {
            return std::nullopt;
        }
        unsigned value = 0;
        for (qsizetype digit = 1; digit <= 4; ++digit) {
            const char16_t unit = text[index + digit].unicode();
            value <<= 4U;
            if (unit >= u'0' && unit <= u'9') {
                value |= static_cast<unsigned>(unit - u'0');
            } else if (unit >= u'A' && unit <= u'F') {
                value |= static_cast<unsigned>(unit - u'A' + 10);
            } else {
                return std::nullopt;
            }
        }
        decoded += QChar(static_cast<char16_t>(value));
        index += 4;
    }
    return decoded;
}

QString arguments(QStringView action, const QString& jobId) {
    return u"action="_s + action + u"&job="_s + percentEncode(jobId);
}

}  // namespace

TaskbarProgress summarizeTaskbarProgress(const QList<Record>& records) {
    Tally running;
    Tally paused;
    Tally failed;
    for (const Record& record : records) {
        if (record.pendingDeletion) {
            continue;
        }
        switch (record.status) {
        case Status::Queued:
        case Status::Downloading:
            running.add(record);
            break;
        case Status::Paused:
            paused.add(record);
            break;
        case Status::Failed:
            failed.add(record);
            break;
        case Status::Done:
            break;
        }
    }
    if (running.count > 0) {
        // The bar covers everything still to come, paused work included, so
        // pausing one of two does not make the bar jump ahead.
        Tally left = running;
        left.count += paused.count;
        left.completed += paused.completed;
        left.total += paused.total;
        left.unknownSize = left.unknownSize || paused.unknownSize;
        return fromTally(left, TaskbarState::Normal);
    }
    if (paused.count > 0) {
        return fromTally(paused, TaskbarState::Paused);
    }
    if (failed.count > 0) {
        return fromTally(failed, TaskbarState::Error);
    }
    return {};
}

QStringList takeNewlyFinished(const QList<Record>& records, QSet<QString>& unfinished) {
    QStringList finished;
    QSet<QString> stillUnfinished;
    for (const Record& record : records) {
        if (record.pendingDeletion) {
            continue;
        }
        if (record.status == Status::Done) {
            if (unfinished.contains(record.jobId)) {
                finished.append(record.jobId);
            }
            continue;
        }
        // A finished file that went missing was announced when it finished;
        // finding it again later is not a second arrival.
        if (record.status == Status::Failed && record.failure == Failure::MissingFile) {
            continue;
        }
        stillUnfinished.insert(record.jobId);
    }
    unfinished = std::move(stillUnfinished);
    return finished;
}

QString notificationTitle(const Record& record) {
    const QString show = record.media.showName.value_or(QString());
    const QString& title = record.media.title;
    if (!show.isEmpty() && !title.isEmpty() && show != title) {
        return show + u" - "_s + title;
    }
    return title.isEmpty() ? show : title;
}

QString readyToWatchToastXml(const QString& title, const QString& jobId) {
    const QString shown = title.isEmpty() ? u"A download has finished."_s : title;
    return u"<toast launch=\""_s + escapeXml(arguments(u"open", jobId)) + u"\">"_s +
           u"<visual><binding template=\"ToastGeneric\">"_s + u"<text>Ready to watch</text>"_s +
           u"<text>"_s + escapeXml(shown) + u"</text>"_s + u"</binding></visual>"_s +
           u"<actions><action content=\"Play\" activationType=\"foreground\" arguments=\""_s +
           escapeXml(arguments(u"play", jobId)) + u"\" /></actions>"_s + u"</toast>"_s;
}

std::optional<ToastAnswer> parseToastArguments(const QString& arguments) {
    static constexpr QStringView kPlayPrefix = u"action=play&job=";
    static constexpr QStringView kOpenPrefix = u"action=open&job=";
    ToastAnswer answer;
    QStringView encoded;
    if (arguments.startsWith(kPlayPrefix)) {
        answer.play = true;
        encoded = QStringView(arguments).mid(kPlayPrefix.size());
    } else if (arguments.startsWith(kOpenPrefix)) {
        encoded = QStringView(arguments).mid(kOpenPrefix.size());
    } else {
        return std::nullopt;
    }
    std::optional<QString> job = percentDecode(encoded);
    if (!job.has_value()) {
        return std::nullopt;
    }
    answer.jobId = std::move(*job);
    return answer;
}

}  // namespace halo::core::downloads
