#include "theme/HaloTheme.h"
#include "theme/Palette.h"
#include "theme/ThemeContext.h"

#include <QColor>
#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QSignalSpy>
#include <QStyleHints>
#include <QTest>

#include <memory>

using halo::app::ColorScheme;
using halo::app::Palette;
using halo::app::ThemeContext;

class ThemeTest : public QObject {
    Q_OBJECT

private slots:
    // Every token of the palette's table names a colour property that holds
    // a real colour in both schemes, so QML never reads an empty one.
    void everyTokenIsAColourInBothSchemes() {
        for (const ColorScheme scheme : {ColorScheme::Dark, ColorScheme::Light}) {
            const Palette palette(scheme);
            for (const halo::app::PaletteToken& token : Palette::tokens()) {
                const QVariant value = palette.property(token.property);
                QVERIFY2(value.isValid(), token.property);
                QVERIFY2(value.value<QColor>().isValid(), token.property);
            }
        }
    }

    void choiceDecidesTheScheme() {
        ThemeContext context(*QGuiApplication::styleHints(), {});
        QSignalSpy changed(&context, &ThemeContext::schemeChanged);

        context.setChoice(ThemeContext::Choice::Light);
        QCOMPARE(context.scheme(), ColorScheme::Light);
        context.setChoice(ThemeContext::Choice::Dark);
        QCOMPARE(context.scheme(), ColorScheme::Dark);
        QVERIFY(changed.count() >= 1);
    }

    void itemsInheritTheContextAndAPinnedScheme() {
        ThemeContext context(
            *QGuiApplication::styleHints(),
            {QStringLiteral("Sans"), QStringLiteral("Display"), QStringLiteral("Mono"), QString()});
        context.setChoice(ThemeContext::Choice::Dark);

        QQmlEngine engine;
        QQmlComponent component(&engine);
        component.setData(R"(
            import QtQuick
            import Halo.App
            Item {
                id: root
                required property ThemeContext themeContext
                HaloTheme.context: root.themeContext
                Item {
                    objectName: "plain"
                    property color ink: HaloTheme.palette.textPrimary
                    property string family: HaloTheme.sansFamily
                }
                Item {
                    HaloTheme.scheme: HaloTheme.Light
                    Item {
                        objectName: "pinned"
                        property color ink: HaloTheme.palette.textPrimary
                    }
                }
            }
        )",
                          QUrl());
        const std::unique_ptr<QObject> root(component.createWithInitialProperties(
            {{QStringLiteral("themeContext"), QVariant::fromValue(&context)}}));
        QVERIFY2(root != nullptr, qPrintable(component.errorString()));

        const Palette dark(ColorScheme::Dark);
        const Palette light(ColorScheme::Light);
        const QVariant darkInk = dark.property("textPrimary");
        const QVariant lightInk = light.property("textPrimary");
        QObject* const plain = root->findChild<QObject*>(QStringLiteral("plain"));
        QObject* const pinned = root->findChild<QObject*>(QStringLiteral("pinned"));
        QVERIFY(plain != nullptr && pinned != nullptr);

        QCOMPARE(plain->property("ink"), darkInk);
        QCOMPARE(plain->property("family").toString(), QStringLiteral("Sans"));
        QCOMPARE(pinned->property("ink"), lightInk);

        // The app theme changes; the pinned subtree does not follow.
        context.setChoice(ThemeContext::Choice::Light);
        QCOMPARE(plain->property("ink"), lightInk);
        QCOMPARE(pinned->property("ink"), lightInk);
        context.setChoice(ThemeContext::Choice::Dark);
        QCOMPARE(plain->property("ink"), darkInk);
        QCOMPARE(pinned->property("ink"), lightInk);
    }
};

QTEST_MAIN(ThemeTest)
#include "tst_theme.moc"
