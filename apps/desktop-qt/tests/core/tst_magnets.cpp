#include "magnets/MagnetPolicy.h"
#include "magnets/MagnetReaders.h"
#include "sync/Capabilities.h"
#include "vectors.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QTest>

using namespace halo::core;
using Qt::Literals::StringLiterals::operator""_s;

// Held to `packages/core/test/vectors/magnets.json`, which the TypeScript and
// Kotlin tests read too.

namespace {

QJsonObject vectors() {
    static const QJsonObject loaded = halo::testing::loadVectors(u"magnets.json"_s);
    return loaded;
}

QString server() {
    return vectors().value(u"server"_s).toString();
}

QJsonValue optional(const std::optional<QString>& value) {
    return value.has_value() ? QJsonValue(*value) : QJsonValue(QJsonValue::Null);
}

QJsonValue optional(const std::optional<int>& value) {
    return value.has_value() ? QJsonValue(*value) : QJsonValue(QJsonValue::Null);
}

QJsonObject toJson(const MagnetFile& file) {
    return {{u"id"_s, file.id},
            {u"name"_s, file.name},
            {u"sizeBytes"_s, static_cast<double>(file.sizeBytes)},
            {u"season"_s, optional(file.season)},
            {u"episode"_s, optional(file.episode)},
            {u"playUrl"_s, file.playUrl}};
}

QJsonObject toJson(const MagnetRequest& request) {
    QJsonArray files;
    for (const MagnetFile& file : request.files) {
        files.append(toJson(file));
    }
    QJsonValue identified = QJsonValue::Null;
    if (request.identified.has_value()) {
        identified = QJsonObject{{u"type"_s, request.identified->type},
                                 {u"id"_s, request.identified->id},
                                 {u"name"_s, request.identified->name},
                                 {u"year"_s, optional(request.identified->year)},
                                 {u"poster"_s, optional(request.identified->poster)}};
    }
    return {{u"id"_s, request.id},
            {u"state"_s, magnetStateName(request.state)},
            {u"reason"_s, optional(request.reason)},
            {u"name"_s, request.name},
            {u"sizeBytes"_s, static_cast<double>(request.sizeBytes)},
            {u"progress"_s, request.progress},
            {u"files"_s, files},
            {u"identified"_s, identified}};
}

/// Every field `expected` names matches, nested objects and arrays included.
bool covers(const QJsonValue& actual, const QJsonValue& expected, QString* where) {
    if (expected.isArray()) {
        const QJsonArray want = expected.toArray();
        if (!actual.isArray() || actual.toArray().size() != want.size()) {
            return false;
        }
        for (int index = 0; index < want.size(); ++index) {
            if (!covers(actual.toArray().at(index), want.at(index), where)) {
                return false;
            }
        }
        return true;
    }
    if (expected.isObject()) {
        const QJsonObject want = expected.toObject();
        for (auto it = want.begin(); it != want.end(); ++it) {
            if (!covers(actual.toObject().value(it.key()), it.value(), where)) {
                *where = it.key() + u" / "_s + *where;
                return false;
            }
        }
        return true;
    }
    return actual == expected;
}

QString formatSize(std::optional<qint64> bytes) {
    if (!bytes.has_value()) {
        return u"UNKNOWN"_s;
    }
    const double gib = static_cast<double>(*bytes) / (1024.0 * 1024.0 * 1024.0);
    return QString::number(gib, 'f', gib >= 10 ? 1 : 2) + u" GB"_s;
}

std::optional<MagnetRequest> request(const QJsonValue& value) {
    const auto read = readMagnet(value, server());
    return read.has_value() ? std::optional(*read) : std::nullopt;
}

/// A request as the card vectors give it: already shaped, never read, so ids
/// the reader would refuse (a dot in a file id) still reach the card.
MagnetRequest shaped(const QJsonObject& object) {
    MagnetRequest shapedRequest;
    shapedRequest.id = object.value(u"id"_s).toString();
    const QString state = object.value(u"state"_s).toString();
    for (const MagnetState kind :
         {MagnetState::Ready, MagnetState::NotCached, MagnetState::Downloading,
          MagnetState::NoVideo, MagnetState::TooLarge, MagnetState::Failed}) {
        if (magnetStateName(kind) == state) {
            shapedRequest.state = kind;
        }
    }
    if (object.value(u"reason"_s).isString()) {
        shapedRequest.reason = object.value(u"reason"_s).toString();
    }
    shapedRequest.name = object.value(u"name"_s).toString();
    shapedRequest.sizeBytes = static_cast<qint64>(object.value(u"sizeBytes"_s).toDouble());
    shapedRequest.progress = object.value(u"progress"_s).toDouble();
    for (const QJsonValue& value : object.value(u"files"_s).toArray()) {
        const QJsonObject file = value.toObject();
        MagnetFile entry;
        entry.id = file.value(u"id"_s).toString();
        entry.name = file.value(u"name"_s).toString();
        entry.sizeBytes = static_cast<qint64>(file.value(u"sizeBytes"_s).toDouble());
        if (file.value(u"season"_s).isDouble()) {
            entry.season = file.value(u"season"_s).toInt();
        }
        if (file.value(u"episode"_s).isDouble()) {
            entry.episode = file.value(u"episode"_s).toInt();
        }
        entry.playUrl = file.value(u"playUrl"_s).toString();
        shapedRequest.files.append(entry);
    }
    if (object.value(u"identified"_s).isObject()) {
        const QJsonObject who = object.value(u"identified"_s).toObject();
        MagnetIdentity identity;
        identity.type = who.value(u"type"_s).toString();
        identity.id = who.value(u"id"_s).toString();
        identity.name = who.value(u"name"_s).toString();
        if (who.value(u"year"_s).isString()) {
            identity.year = who.value(u"year"_s).toString();
        }
        if (who.value(u"poster"_s).isString()) {
            identity.poster = who.value(u"poster"_s).toString();
        }
        shapedRequest.identified = identity;
    }
    return shapedRequest;
}

MagnetPhase phaseOf(const QString& name) {
    if (name == u"checking"_s) {
        return MagnetPhase::Checking;
    }
    if (name == u"answered"_s) {
        return MagnetPhase::Answered;
    }
    if (name == u"failed"_s) {
        return MagnetPhase::Failed;
    }
    if (name == u"stopped"_s) {
        return MagnetPhase::Stopped;
    }
    return MagnetPhase::Unavailable;
}

}  // namespace

class MagnetsTest : public QObject {
    Q_OBJECT

private slots:
    void capabilities() {
        for (const QJsonValue& rowValue : vectors().value(u"capabilities"_s).toArray()) {
            const QJsonObject row = rowValue.toObject();
            const Capabilities got = readCapabilities(row.value(u"body"_s).toObject());
            const QJsonObject want = row.value(u"expect"_s).toObject();
            QCOMPARE(got.people, want.value(u"people"_s).toBool());
            QCOMPARE(got.lookup, want.value(u"lookup"_s).toBool());
            QCOMPARE(got.magnets, want.value(u"magnets"_s).toBool());
            QCOMPARE(got.magnetsCachedOnly, want.value(u"magnetsCachedOnly"_s).toBool());
        }
    }

    void playLinksAreRebuiltOnTheAppServerOrRefused() {
        const QJsonObject links = vectors().value(u"playLinks"_s).toObject();
        for (const QJsonValue& rowValue : links.value(u"rebuilt"_s).toArray()) {
            const QJsonObject row = rowValue.toObject();
            QCOMPARE(
                magnetPlayLinkOn(row.value(u"url"_s).toString(), row.value(u"on"_s).toString()),
                std::optional(row.value(u"link"_s).toString()));
        }
        for (const QJsonValue& url : links.value(u"refused"_s).toArray()) {
            QVERIFY2(!magnetPlayLinkOn(url.toString(), server()).has_value(),
                     qPrintable(url.toString().left(100)));
        }
        for (const QJsonValue& rowValue : links.value(u"refusedServer"_s).toArray()) {
            const QJsonObject row = rowValue.toObject();
            QVERIFY(!magnetPlayLinkOn(row.value(u"url"_s).toString(), row.value(u"on"_s).toString())
                         .has_value());
        }
    }

    void acceptedAnswers() {
        for (const QJsonValue& rowValue : vectors().value(u"readerAccepted"_s).toArray()) {
            const QJsonObject row = rowValue.toObject();
            const QString label = row.value(u"case"_s).toString();
            const auto got = request(row.value(u"body"_s));
            QVERIFY2(got.has_value(), qPrintable(label));
            QJsonObject want = row.value(u"expect"_s).toObject();
            const QJsonValue nameLength = want.take(u"nameLength"_s);
            const QJsonValue namePrefix = want.take(u"namePrefix"_s);
            QString where;
            QVERIFY2(covers(toJson(*got), want, &where), qPrintable(label + u": "_s + where));
            if (nameLength.isDouble()) {
                QCOMPARE(got->name.size(), nameLength.toInt());
            }
            if (namePrefix.isString()) {
                QVERIFY2(got->name.startsWith(namePrefix.toString()), qPrintable(label));
            }
        }
    }

    void refusedAnswers() {
        int index = 0;
        for (const QJsonValue& body : vectors().value(u"readerRefused"_s).toArray()) {
            QVERIFY2(!request(body).has_value(), qPrintable(u"refused[%1]"_s.arg(index)));
            ++index;
        }
    }

    void theFileATitlePageOffers() {
        for (const QJsonValue& rowValue : vectors().value(u"fileFor"_s).toArray()) {
            const QJsonObject row = rowValue.toObject();
            const MagnetRequest magnet = shaped(row.value(u"magnet"_s).toObject());
            const auto file = magnetFileFor(magnet, row.value(u"type"_s).toString(),
                                            row.value(u"videoId"_s).toString());
            const QJsonValue want = row.value(u"file"_s);
            QVERIFY2(file.has_value() == !want.isNull(),
                     qPrintable(row.value(u"videoId"_s).toString()));
            if (file.has_value()) {
                QCOMPARE(file->id, want.toString());
            }
        }
    }

    void theActionCard() {
        int index = 0;
        for (const QJsonValue& rowValue : vectors().value(u"cards"_s).toArray()) {
            const QJsonObject row = rowValue.toObject();
            MagnetCardInput input;
            input.phase = phaseOf(row.value(u"phase"_s).toString());
            input.linkName = u"Dune.2021.2160p"_s;
            input.cachedOnly = true;
            input.formatSize = formatSize;
            if (row.contains(u"request"_s)) {
                input.request = shaped(row.value(u"request"_s).toObject());
            }
            const MagnetCard card = buildMagnetCard(input);
            const QString label = u"card %1"_s.arg(index++);
            QJsonObject got{
                {u"tone"_s, magnetToneName(card.tone)},
                {u"showsPoster"_s, card.showsPoster},
                {u"title"_s, card.title},
                {u"mono"_s, card.mono},
                {u"plain"_s, card.plain},
                {u"tail"_s, card.tail},
                {u"secondary"_s, card.secondary},
                {u"progress"_s, card.progress.has_value() ? QJsonValue(*card.progress)
                                                          : QJsonValue(QJsonValue::Null)},
                {u"action"_s, magnetActionName(card.action)},
                {u"actionLabel"_s, card.actionLabel}};
            QJsonObject want = row.value(u"expect"_s).toObject();
            const QJsonValue identityId = want.take(u"identityId"_s);
            const QJsonValue fileId = want.take(u"unidentifiedFileId"_s);
            QString where;
            QVERIFY2(covers(got, want, &where), qPrintable(label + u": "_s + where));
            if (!identityId.isUndefined()) {
                QCOMPARE(card.identity.has_value() ? QJsonValue(card.identity->id)
                                                   : QJsonValue(QJsonValue::Null),
                         identityId);
            }
            if (!fileId.isUndefined()) {
                QCOMPARE(card.unidentifiedFile.has_value() ? QJsonValue(card.unidentifiedFile->id)
                                                           : QJsonValue(QJsonValue::Null),
                         fileId);
            }
            if (row.contains(u"expectTailStartsWith"_s)) {
                QVERIFY2(card.tail.startsWith(row.value(u"expectTailStartsWith"_s).toString()),
                         qPrintable(label + u": "_s + card.tail));
            }
            for (const QString& text :
                 {card.title, card.secondary, card.mono, card.plain, card.tail, card.actionLabel}) {
                QVERIFY2(!text.contains(QChar(0x2014)), qPrintable(label + u" uses an em dash"_s));
            }
        }
    }

    void aServerThatFetchesUncachedTorrentsWordsNotCachedOtherwise() {
        const auto magnet = request(
            QJsonObject{{u"id"_s, u"mg_a"_s}, {u"state"_s, u"not_cached"_s}, {u"sizeBytes"_s, 0}});
        QVERIFY(magnet.has_value());
        MagnetCardInput input;
        input.phase = MagnetPhase::Answered;
        input.request = magnet;
        input.cachedOnly = false;
        input.formatSize = formatSize;
        QCOMPARE(
            buildMagnetCard(input).secondary,
            u"The server's debrid account couldn't start it. Try another magnet for the same title."_s);
    }
};

QTEST_MAIN(MagnetsTest)
#include "tst_magnets.moc"
