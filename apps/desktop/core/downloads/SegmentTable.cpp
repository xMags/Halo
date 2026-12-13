#include "downloads/SegmentTable.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>

namespace halo::core::downloads {

namespace {

constexpr int kTableVersion = 1;
/// A table is rebuilt from a file anyone can edit; this bounds what it costs.
constexpr qsizetype kMaxSavedSegments = 4096;

/// A JSON number that is a whole, non-negative value. Doubles hold integers
/// exactly up to 2^53, far beyond any file.
std::optional<quint64> wholeNumber(const QJsonValue& value) {
    if (!value.isDouble()) {
        return std::nullopt;
    }
    const double number = value.toDouble();
    if (number < 0.0 || number > 9007199254740992.0 ||
        number != static_cast<double>(static_cast<quint64>(number))) {
        return std::nullopt;
    }
    return static_cast<quint64>(number);
}

}  // namespace

QByteArray encodeTable(const SavedTable& table) {
    QJsonArray segments;
    for (const SavedSegment& segment : table.segments) {
        segments.append(QJsonObject{{QStringLiteral("start"), static_cast<double>(segment.start)},
                                    {QStringLiteral("end"), static_cast<double>(segment.end)},
                                    {QStringLiteral("done"), static_cast<double>(segment.done)}});
    }
    return QJsonDocument(QJsonObject{{QStringLiteral("version"), table.version},
                                     {QStringLiteral("total"), static_cast<double>(table.total)},
                                     {QStringLiteral("validator"), table.validator},
                                     {QStringLiteral("segments"), segments}})
        .toJson(QJsonDocument::Compact);
}

std::optional<SavedTable> decodeTable(const QByteArray& raw) {
    const QJsonDocument document = QJsonDocument::fromJson(raw);
    if (!document.isObject()) {
        return std::nullopt;
    }
    const QJsonObject object = document.object();
    const auto total = wholeNumber(object.value(QStringLiteral("total")));
    const QJsonValue segments = object.value(QStringLiteral("segments"));
    if (!total.has_value() || !object.value(QStringLiteral("version")).isDouble() ||
        !object.value(QStringLiteral("validator")).isString() || !segments.isArray() ||
        segments.toArray().size() > kMaxSavedSegments) {
        return std::nullopt;
    }
    SavedTable table;
    table.version = object.value(QStringLiteral("version")).toInt(-1);
    table.total = *total;
    table.validator = object.value(QStringLiteral("validator")).toString();
    for (const QJsonValue& value : segments.toArray()) {
        const QJsonObject row = value.toObject();
        const auto start = wholeNumber(row.value(QStringLiteral("start")));
        const auto end = wholeNumber(row.value(QStringLiteral("end")));
        const auto done = wholeNumber(row.value(QStringLiteral("done")));
        if (!start.has_value() || !end.has_value() || !done.has_value()) {
            return std::nullopt;
        }
        table.segments.append({*start, *end, *done});
    }
    return table;
}

QString tablePath(const QString& partPath) {
    return partPath + QStringLiteral(".segments");
}

QString tableTempPath(const QString& tablePath) {
    return tablePath + QStringLiteral(".tmp");
}

SegmentTable SegmentTable::contiguous(quint64 done, quint64 end) {
    SegmentTable table;
    if (done > 0) {
        table.push(0, done, done);
    }
    if (end > done) {
        table.push(done, end, done);
    }
    return table;
}

std::optional<SegmentTable> SegmentTable::restore(const SavedTable& saved, quint64 total,
                                                  const QString& validator, quint64 partLength) {
    if (validator.isEmpty() || saved.version != kTableVersion || total == 0 ||
        saved.total != total || saved.validator != validator || partLength > total ||
        saved.segments.isEmpty() || saved.segments.size() > kMaxSavedSegments) {
        return std::nullopt;
    }
    QList<SavedSegment> folded;
    quint64 expected = 0;
    for (const SavedSegment& segment : saved.segments) {
        if (segment.end < segment.start) {
            return std::nullopt;
        }
        const quint64 length = segment.end - segment.start;
        if (segment.start != expected || length == 0 || segment.done > length ||
            segment.start + segment.done > partLength) {
            return std::nullopt;
        }
        expected = segment.end;
        if (!folded.isEmpty() && folded.last().done == folded.last().end - folded.last().start) {
            folded.last().done += segment.done;
            folded.last().end = segment.end;
        } else {
            folded.append(segment);
        }
    }
    if (expected != total) {
        return std::nullopt;
    }
    SegmentTable table;
    for (const SavedSegment& segment : folded) {
        table.push(segment.start, segment.end, segment.start + segment.done);
    }
    return table;
}

SavedTable SegmentTable::saved(quint64 total, const QString& validator) const {
    SavedTable table;
    table.version = kTableVersion;
    table.total = total;
    table.validator = validator;
    for (const Segment& segment : segments_) {
        table.segments.append(
            {segment.start, segment.end, std::min(segment.position, segment.end) - segment.start});
    }
    return table;
}

void SegmentTable::push(quint64 start, quint64 end, quint64 position) {
    Segment segment;
    segment.key = nextKey_++;
    segment.start = start;
    segment.end = end;
    segment.position = position;
    segments_.append(std::move(segment));
}

qsizetype SegmentTable::indexOf(quint32 key) const {
    for (qsizetype index = 0; index < segments_.size(); ++index) {
        if (segments_.at(index).key == key) {
            return index;
        }
    }
    return -1;
}

const Segment* SegmentTable::get(quint32 key) const {
    const qsizetype index = indexOf(key);
    return index < 0 ? nullptr : &segments_.at(index);
}

Segment* SegmentTable::get(quint32 key) {
    const qsizetype index = indexOf(key);
    return index < 0 ? nullptr : &segments_[index];
}

const Segment* SegmentTable::nextOf(quint32 key) const {
    const Segment* segment = get(key);
    if (segment == nullptr) {
        return nullptr;
    }
    for (const Segment& other : segments_) {
        if (other.start == segment->end) {
            return &other;
        }
    }
    return nullptr;
}

const Segment* SegmentTable::previousOf(quint32 key) const {
    const Segment* segment = get(key);
    if (segment == nullptr) {
        return nullptr;
    }
    for (const Segment& other : segments_) {
        if (other.end == segment->start && other.end != kUnboundedEnd) {
            return &other;
        }
    }
    return nullptr;
}

std::optional<PlanStep> SegmentTable::choose(Clock::time_point now, quint64 minSplitBytes) const {
    QList<PlanSegment> plan;
    plan.reserve(segments_.size());
    for (const Segment& segment : segments_) {
        if (segment.end == kUnboundedEnd) {
            return std::nullopt;
        }
        const bool waiting = segment.retryAt.has_value() && *segment.retryAt > now;
        plan.append({segment.start, segment.end, segment.position,
                     segment.connection.has_value() || waiting});
    }
    return chooseWork(plan, minSplitBytes);
}

std::optional<quint32> SegmentTable::takeStep(const PlanStep& step) {
    if (const auto* resume = std::get_if<ResumeSegment>(&step)) {
        if (resume->index < 0 || resume->index >= segments_.size()) {
            return std::nullopt;
        }
        return segments_.at(resume->index).key;
    }
    const auto& cut = std::get<SplitSegment>(step);
    return split(cut.index, cut.at);
}

std::optional<quint32> SegmentTable::split(qsizetype index, quint64 at) {
    if (index < 0 || index >= segments_.size()) {
        return std::nullopt;
    }
    Segment& segment = segments_[index];
    if (at <= segment.position || at >= segment.end) {
        return std::nullopt;
    }
    const quint64 end = segment.end;
    segment.end = at;
    Segment rest;
    rest.key = nextKey_++;
    rest.start = at;
    rest.end = end;
    rest.position = at;
    const quint32 key = rest.key;
    segments_.insert(index + 1, std::move(rest));
    return key;
}

bool SegmentTable::absorbNext(quint32 key) {
    const qsizetype index = indexOf(key);
    if (index < 0) {
        return false;
    }
    const quint64 end = segments_.at(index).end;
    if (end == kUnboundedEnd) {
        return false;
    }
    for (qsizetype next = 0; next < segments_.size(); ++next) {
        const Segment& taken = segments_.at(next);
        if (taken.start != end) {
            continue;
        }
        if (taken.connection.has_value() || taken.position != taken.start) {
            return false;
        }
        const quint64 newEnd = taken.end;
        segments_.removeAt(next);
        segments_[indexOf(key)].end = newEnd;
        return true;
    }
    return false;
}

void SegmentTable::begin(quint32 key, quint64 connection) {
    Segment* segment = get(key);
    if (segment == nullptr) {
        return;
    }
    segment->connection = connection;
    segment->retryAt.reset();
    if (segment->position == segment->start) {
        segment->head.clear();
        segment->headFromStart = true;
    }
}

void SegmentTable::release(quint32 key) {
    if (Segment* segment = get(key)) {
        segment->connection.reset();
    }
}

bool SegmentTable::verifyOverlap(Segment& segment) {
    if (segment.overlapFromPrevious.isEmpty() || !segment.headFromStart) {
        return true;
    }
    const qsizetype compared = std::min(segment.head.size(), segment.overlapFromPrevious.size());
    if (segment.head.first(compared) != segment.overlapFromPrevious.first(compared)) {
        return false;
    }
    if (compared == segment.overlapFromPrevious.size()) {
        segment.overlapFromPrevious.clear();
    }
    return true;
}

bool SegmentTable::record(quint32 key, QByteArrayView bytes) {
    Segment* segment = get(key);
    if (segment == nullptr) {
        return true;
    }
    const quint64 into = segment->position - segment->start;
    if (segment->headFromStart && into < static_cast<quint64>(kOverlapBytes) &&
        into == static_cast<quint64>(segment->head.size())) {
        const qsizetype take = std::min(kOverlapBytes - segment->head.size(), bytes.size());
        segment->head.append(bytes.first(take));
        if (!verifyOverlap(*segment)) {
            return false;
        }
    }
    segment->position += static_cast<quint64>(bytes.size());
    return true;
}

qsizetype SegmentTable::overlapWanted(quint32 key, quint64 total) const {
    const Segment* segment = get(key);
    const Segment* next = nextOf(key);
    if (segment == nullptr || next == nullptr) {
        return 0;
    }
    if (!next->headFromStart && next->position != next->start) {
        return 0;
    }
    const quint64 left = total > segment->end ? total - segment->end : 0;
    return static_cast<qsizetype>(std::min<quint64>(left, static_cast<quint64>(kOverlapBytes)));
}

bool SegmentTable::handOverOverlap(quint32 key, const QByteArray& overlap) {
    const Segment* segment = get(key);
    if (segment == nullptr) {
        return true;
    }
    const quint64 end = segment->end;
    for (Segment& next : segments_) {
        if (next.start == end) {
            next.overlapFromPrevious = overlap;
            return verifyOverlap(next);
        }
    }
    return true;
}

quint64 SegmentTable::received() const {
    quint64 sum = 0;
    for (const Segment& segment : segments_) {
        sum += std::min(segment.position, segment.end) - segment.start;
    }
    return sum;
}

bool SegmentTable::isComplete() const {
    return std::ranges::all_of(segments_,
                               [](const Segment& segment) { return segment.isComplete(); });
}

std::optional<SegmentTable::Clock::time_point> SegmentTable::nextRetry(
    Clock::time_point now) const {
    std::optional<Clock::time_point> earliest;
    for (const Segment& segment : segments_) {
        if (segment.connection.has_value() || !segment.retryAt.has_value() ||
            *segment.retryAt <= now) {
            continue;
        }
        if (!earliest.has_value() || *segment.retryAt < *earliest) {
            earliest = segment.retryAt;
        }
    }
    return earliest;
}

}  // namespace halo::core::downloads
