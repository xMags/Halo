#include "rules/ActionEntries.h"
#include "vectors.h"

#include <QJsonArray>
#include <QTest>

using halo::core::isActionEntry;
using halo::core::isActionStream;

namespace {

std::optional<QString> optionalString(const QJsonObject& object, const QString& key) {
    const QJsonValue value = object.value(key);
    if (!value.isString()) {
        return std::nullopt;
    }
    return value.toString();
}

}  // namespace

class ActionEntriesTest : public QObject {
    Q_OBJECT

private slots:
    void vectorsAreLoaded() {
        const QJsonObject vectors =
            halo::testing::loadVectors(QStringLiteral("action-entries.json"));
        QVERIFY(vectors.value(QStringLiteral("entries")).toArray().size() > 10);
        QVERIFY(vectors.value(QStringLiteral("streams")).toArray().size() > 5);
    }

    void entriesFollowTheVectors() {
        const QJsonArray entries = halo::testing::loadVectors(QStringLiteral("action-entries.json"))
                                       .value(QStringLiteral("entries"))
                                       .toArray();
        for (const QJsonValue& value : entries) {
            const QJsonObject entry = value.toObject();
            QCOMPARE_EQ(isActionEntry(entry.value(QStringLiteral("id")).toString(),
                                      optionalString(entry, QStringLiteral("title"))),
                        entry.value(QStringLiteral("action")).toBool());
        }
    }

    void streamsFollowTheVectors() {
        const QJsonArray streams = halo::testing::loadVectors(QStringLiteral("action-entries.json"))
                                       .value(QStringLiteral("streams"))
                                       .toArray();
        for (const QJsonValue& value : streams) {
            const QJsonObject stream = value.toObject();
            // The vectors call a stream's `name` field `label`, since `name`
            // is the case's own name.
            QCOMPARE_EQ(isActionStream(optionalString(stream, QStringLiteral("url")),
                                       optionalString(stream, QStringLiteral("label")),
                                       optionalString(stream, QStringLiteral("title")),
                                       optionalString(stream, QStringLiteral("description"))),
                        stream.value(QStringLiteral("action")).toBool());
        }
    }
};

QTEST_APPLESS_MAIN(ActionEntriesTest)
#include "tst_action_entries.moc"
