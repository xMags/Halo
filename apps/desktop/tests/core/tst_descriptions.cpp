#include "rules/Descriptions.h"
#include "vectors.h"

#include <QJsonArray>
#include <QTest>

using halo::core::endAtWord;
using halo::core::withWholeWords;

class DescriptionsTest : public QObject {
    Q_OBJECT

private slots:
    void descriptionsFollowTheVectors() {
        const QJsonArray cases = halo::testing::loadVectors(QStringLiteral("descriptions.json"))
                                     .value(QStringLiteral("descriptions"))
                                     .toArray();
        QVERIFY(!cases.isEmpty());
        for (const QJsonValue& value : cases) {
            const QJsonObject row = value.toObject();
            QCOMPARE(endAtWord(row.value(QStringLiteral("text")).toString()),
                     row.value(QStringLiteral("ended")).toString());
        }
    }

    void aTitleWithoutTextIsLeftAlone() {
        const QJsonObject bare{{QStringLiteral("id"), QStringLiteral("tt1")}};
        QCOMPARE(withWholeWords(bare), bare);
        const QJsonObject empty{{QStringLiteral("description"), QJsonValue::Null}};
        QCOMPARE(withWholeWords(empty), empty);
    }
};

QTEST_APPLESS_MAIN(DescriptionsTest)
#include "tst_descriptions.moc"
