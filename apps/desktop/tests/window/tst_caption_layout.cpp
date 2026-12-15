#include "window/generic/CaptionLayout.h"

#include <QTest>

using halo::platform::CaptionLayout;
using halo::platform::parseCaptionLayout;

class CaptionLayoutTest : public QObject {
    Q_OBJECT

private slots:
    void buttonsAtTheEnd() {
        const CaptionLayout layout = parseCaptionLayout(QStringLiteral("appmenu:minimize,maximize,close"));
        QCOMPARE(layout.buttons, QStringList({"minimize", "maximize", "close"}));
        QVERIFY(!layout.leading);
    }

    void buttonsAtTheStartKeepTheirOrder() {
        const CaptionLayout layout = parseCaptionLayout(QStringLiteral("close,minimize,maximize:appmenu"));
        QCOMPARE(layout.buttons, QStringList({"close", "minimize", "maximize"}));
        QVERIFY(layout.leading);
    }

    void closeAloneAtTheEnd() {
        // GNOME's own default: a close button alone, at the end.
        const CaptionLayout layout = parseCaptionLayout(QStringLiteral("appmenu:close"));
        QCOMPARE(layout.buttons, QStringList({"close"}));
        QVERIFY(!layout.leading);
    }

    void otherNamesAndSpacesAreSkipped() {
        const CaptionLayout layout =
            parseCaptionLayout(QStringLiteral(" icon , close ,spacer:menu,unknown"));
        QCOMPARE(layout.buttons, QStringList({"close"}));
        QVERIFY(layout.leading);
    }

    void bothSidesGoTogetherAtTheStart() {
        const CaptionLayout layout = parseCaptionLayout(QStringLiteral("close:minimize,maximize,close"));
        QCOMPARE(layout.buttons, QStringList({"close", "minimize", "maximize"}));
        QVERIFY(layout.leading);
    }

    void noColonMeansTheEnd() {
        const CaptionLayout layout = parseCaptionLayout(QStringLiteral("minimize,close"));
        QCOMPARE(layout.buttons, QStringList({"minimize", "close"}));
        QVERIFY(!layout.leading);
    }

    void aLayoutWithoutButtonsHasNone() {
        QVERIFY(parseCaptionLayout(QStringLiteral("appmenu:")).buttons.isEmpty());
        QVERIFY(parseCaptionLayout(QString()).buttons.isEmpty());
    }
};

QTEST_GUILESS_MAIN(CaptionLayoutTest)
#include "tst_caption_layout.moc"
