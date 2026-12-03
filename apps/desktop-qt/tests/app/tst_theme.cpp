#include "theme/HaloTheme.h"
#include "theme/Palette.h"
#include "theme/ThemeContext.h"

#include <QFile>
#include <QGuiApplication>
#include <QHash>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QStyleHints>
#include <QTest>

#include <cmath>
#include <memory>

using halo::app::ColorScheme;
using halo::app::Palette;
using halo::app::ThemeContext;

namespace {

/// The declarations of one rule block of `tokens.css`: name to raw value.
QHash<QString, QString> declarations(const QString& css, const QString& from, const QString& to) {
    const qsizetype start = css.indexOf(from);
    const qsizetype end = css.indexOf(to, start);
    QHash<QString, QString> found;
    if (start < 0 || end < 0) {
        return found;
    }
    static const QRegularExpression declaration(QStringLiteral("--([a-z0-9-]+):\\s*([^;]+);"));
    auto matches = declaration.globalMatch(css.mid(start, end - start));
    while (matches.hasNext()) {
        const QRegularExpressionMatch match = matches.next();
        found.insert(match.captured(1), match.captured(2).trimmed());
    }
    return found;
}

/// A CSS colour as Qt holds it, or an invalid colour when the value is not one.
QColor cssColour(const QString& value) {
    static const QRegularExpression rgba(
        QStringLiteral("^rgba\\((\\d+),\\s*(\\d+),\\s*(\\d+),\\s*([0-9.]+)\\)$"));
    const QRegularExpressionMatch match = rgba.match(value);
    if (match.hasMatch()) {
        return {match.captured(1).toInt(), match.captured(2).toInt(), match.captured(3).toInt(),
                static_cast<int>(std::lround(match.captured(4).toDouble() * 255.0))};
    }
    return value.startsWith(u'#') ? QColor::fromString(value) : QColor();
}

}  // namespace

class ThemeTest : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() {
        QFile file(QStringLiteral(HALO_TOKENS_CSS));
        QVERIFY2(file.open(QIODevice::ReadOnly), HALO_TOKENS_CSS);
        const QString css = QString::fromUtf8(file.readAll());
        dark_ = declarations(css, QStringLiteral(".theme-dark {"), QStringLiteral("Tokens: light"));
        light_ = declarations(css, QStringLiteral(":root[data-theme='light'] {"),
                              QStringLiteral("Covers the frame"));
        QVERIFY(dark_.size() > 60);
        QVERIFY(light_.size() > 60);
    }

    void paletteMatchesTheTokenFile_data() {
        QTest::addColumn<bool>("dark");
        QTest::newRow("dark") << true;
        QTest::newRow("light") << false;
    }

    void paletteMatchesTheTokenFile() {
        QFETCH(bool, dark);
        const Palette palette(dark ? ColorScheme::Dark : ColorScheme::Light);
        const QHash<QString, QString>& css = dark ? dark_ : light_;

        for (const halo::app::PaletteToken& token : Palette::tokens()) {
            // A token the light block leaves out keeps its dark value, as the
            // cascade does.
            const QString name = QString::fromLatin1(token.cssName);
            const QString value = css.contains(name) ? css.value(name) : dark_.value(name);
            const QColor expected = cssColour(value);
            QVERIFY2(expected.isValid(), token.cssName);
            QCOMPARE(palette.property(token.property).value<QColor>(), expected);
        }
    }

    void everyColourTokenHasAProperty() {
        QSet<QString> known;
        for (const halo::app::PaletteToken& token : Palette::tokens()) {
            known.insert(QString::fromLatin1(token.cssName));
        }
        for (auto it = dark_.cbegin(); it != dark_.cend(); ++it) {
            if (cssColour(it.value()).isValid()) {
                QVERIFY2(known.contains(it.key()), qPrintable(it.key()));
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

private:
    QHash<QString, QString> dark_;
    QHash<QString, QString> light_;
};

QTEST_MAIN(ThemeTest)
#include "tst_theme.moc"
