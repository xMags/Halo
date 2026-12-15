#include "icons/IconImageProvider.h"

#include <QColor>
#include <QCoreApplication>
#include <QEvent>
#include <QFile>
#include <QFont>
#include <QFontDatabase>
#include <QFontInfo>
#include <QImage>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickRenderTarget>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTest>

#include <memory>

using Qt::Literals::StringLiterals::operator""_s;

// The sizes and rules of the shared controls and components, held to the
// values of the retired Tauri client's style sheets (`src/styles/`).
class MetricsTest : public QObject {
    Q_OBJECT

private:
    /// Builds the object the QML `body` describes, with the modules imported.
    std::unique_ptr<QObject> create(const QByteArray& body) {
        QQmlComponent component(&engine_);
        component.setData("import QtQuick\nimport Halo.App\nimport Halo.Ui\n" + body, QUrl());
        std::unique_ptr<QObject> object(component.create());
        if (!object) {
            qWarning().noquote() << component.errorString();
        }
        return object;
    }

    QQmlEngine engine_;

private slots:
    void initTestCase() {
        // The engine owns its image providers.
        engine_.addImageProvider(
            QString::fromLatin1(halo::app::IconImageProvider::kProviderId),
            new halo::app::IconImageProvider);  // NOLINT(cppcoreguidelines-owning-memory)
    }

    void updatesExistingItemsWhenTheSameWindowChangesScale() {
        QImage image(320, 200, QImage::Format_ARGB32_Premultiplied);
        QQuickWindow window;
        const auto changeScale = [&window, &image](qreal scale) {
            auto target = QQuickRenderTarget::fromPaintDevice(&image);
            target.setDevicePixelRatio(scale);
            window.setRenderTarget(target);
            QEvent change(QEvent::DevicePixelRatioChange);
            QCoreApplication::sendEvent(&window, &change);
        };
        changeScale(1.25);
        const auto object = create(R"(FillGrid {
            minimumCellWidth: 90; itemHeight: 48; width: 101
            readonly property real stroke: PixelAlign.grid.pixels(1)
            readonly property real hairline: PixelAlign.hairline
        })");
        auto* grid = qobject_cast<QQuickItem*>(object.get());
        QVERIFY(grid);
        grid->setParentItem(window.contentItem());
        QCOMPARE(grid->property("itemWidth").toDouble(), 126.0 / 1.25);
        QCOMPARE(grid->property("stroke").toDouble(), 1.0 / 1.25);

        changeScale(1.5);
        QCOMPARE(grid->property("itemWidth").toDouble(), 151.0 / 1.5);
        QCOMPARE(grid->property("stroke").toDouble(), 2.0 / 1.5);
        QCOMPARE(grid->property("hairline").toDouble(), 1.0 / 1.5);

        changeScale(1.25);
        QCOMPARE(grid->property("itemWidth").toDouble(), 126.0 / 1.25);
        QCOMPARE(grid->property("stroke").toDouble(), 1.0 / 1.25);
        QCOMPARE(grid->property("hairline").toDouble(), 1.0 / 1.25);
    }

    void implicitSizes_data() {
        QTest::addColumn<QByteArray>("qml");
        QTest::addColumn<int>("width");
        QTest::addColumn<int>("height");

        // -1: the width follows the content and is not checked here.
        QTest::newRow("button") << QByteArray("Button { text: 'A' }") << -1 << 32;
        QTest::newRow("button 28")
            << QByteArray("Button { text: 'A'; controlHeight: 28 }") << -1 << 28;
        QTest::newRow("button 36")
            << QByteArray("Button { text: 'A'; controlHeight: 36 }") << -1 << 36;
        QTest::newRow("icon button") << QByteArray("IconButton { iconName: 'more' }") << 32 << 32;
        QTest::newRow("icon button 28")
            << QByteArray("IconButton { iconName: 'more'; controlSize: 28 }") << 28 << 28;
        QTest::newRow("toggle") << QByteArray("Toggle {}") << 44 << 20;
        QTest::newRow("slider") << QByteArray("Slider {}") << 200 << 32;
        QTest::newRow("text field") << QByteArray("TextField {}") << 200 << 32;
        QTest::newRow("text field 36")
            << QByteArray("TextField { controlHeight: 36 }") << 200 << 36;
        QTest::newRow("search box") << QByteArray("SearchBox {}") << 300 << 32;
        QTest::newRow("search box large") << QByteArray("SearchBox { large: true }") << 480 << 36;
        QTest::newRow("combo box") << QByteArray("ComboBox { labels: ['A', 'B'] }") << 148 << 32;
        QTest::newRow("menu item") << QByteArray("MenuItem { text: 'A' }") << -1 << 34;
        QTest::newRow("progress bar") << QByteArray("ProgressBar {}") << 200 << 3;
        QTest::newRow("progress ring") << QByteArray("ProgressRing {}") << 32 << 32;
        QTest::newRow("spinner") << QByteArray("Spinner {}") << 12 << 12;
        QTest::newRow("medal") << QByteArray("QualityMedal { plate: '4K' }") << 96 << 30;
        QTest::newRow("medal small")
            << QByteArray("QualityMedal { plate: '4K'; size: QualityMedal.Size.Small }") << 78
            << 22;
        QTest::newRow("medal large")
            << QByteArray("QualityMedal { plate: '4K'; size: QualityMedal.Size.Large }") << 112
            << 36;
        // A 2:3 poster, then 8 + 20 for the title and 3 + 16 for the meta line.
        QTest::newRow("poster card")
            << QByteArray("PosterCard { title: 'A'; width: 132 }") << 132 << 198 + 47;
        QTest::newRow("poster skeleton")
            << QByteArray("PosterCardSkeleton { width: 148 }") << 132 << 222 + 47;
        QTest::newRow("section header") << QByteArray("SectionHeader { title: 'A' }") << -1 << 72;
        QTest::newRow("section header with tabs")
            << QByteArray("SectionHeader { title: 'A'; tabs: ['All (1)'] }") << -1 << 114;
    }

    void implicitSizes() {
        QFETCH(QByteArray, qml);
        QFETCH(int, width);
        QFETCH(int, height);

        const std::unique_ptr<QObject> object = create(qml);
        QVERIFY(object);
        if (width >= 0) {
            QCOMPARE(object->property("implicitWidth").toInt(), width);
        }
        QCOMPARE(object->property("implicitHeight").toInt(), height);
    }

    void qualityMedalLettering_data() {
        QTest::addColumn<QByteArray>("size");
        QTest::addColumn<double>("platePixels");
        QTest::addColumn<double>("tagPixels");
        QTest::newRow("small") << QByteArray("Small") << 10.5 << 8.5;
        QTest::newRow("medium") << QByteArray("Medium") << 13.0 << 10.5;
        QTest::newRow("large") << QByteArray("Large") << 15.0 << 12.0;
    }

    void qualityMedalLettering() {
        QFETCH(QByteArray, size);
        QFETCH(double, platePixels);
        QFETCH(double, tagPixels);
        const auto medal = create(
            "QualityMedal { plate: '4K'; tag: 'HDR'; finish: 'gold'; "
            "size: QualityMedal.Size." +
            size + " }");
        QVERIFY(medal);
        int labels = 0;
        for (const auto* item : medal->findChildren<QQuickItem*>()) {
            const auto text = item->property("text").toString();
            if (text != u"4K" && text != u"HDR") {
                continue;
            }
            ++labels;
            const auto font = item->property("font").value<QFont>();
            QCOMPARE(font.weight(), QFont::Bold);
            QCOMPARE(font.pointSizeF() * 96 / 72, text == u"4K" ? platePixels : tagPixels);
        }
        QCOMPARE(labels, 2);
    }

    void subtitlePreviewFollowsSyncedScale() {
        const auto preview = create("SubtitlePreview { width: 360; height: 96; outlineStep: 0 }");
        QVERIFY(preview);
        const auto sample = preview->property("sample").toString();
        for (const int percent : {100, 103, 125}) {
            QVERIFY(preview->setProperty("scalePercent", percent));
            int captions = 0;
            for (const auto* item : preview->findChildren<QQuickItem*>()) {
                if (item->property("text").toString() == sample) {
                    const auto font = item->property("font").value<QFont>();
                    QCOMPARE(font.pointSizeF(), 15.0 * percent / 100);
                    ++captions;
                }
            }
            QCOMPARE(captions, 2);  // Foreground and shadow.
        }
    }

    void buttonPaddingFollowsItsHeight() {
        const std::unique_ptr<QObject> standard = create("Button { text: 'A' }");
        const std::unique_ptr<QObject> small = create("Button { text: 'A'; controlHeight: 28 }");
        const std::unique_ptr<QObject> subtle =
            create("Button { text: 'A'; kind: Button.Kind.Subtle }");
        QVERIFY(standard && small && subtle);
        QCOMPARE(standard->property("leftPadding").toInt(), 16);
        QCOMPARE(small->property("leftPadding").toInt(), 11);
        QCOMPARE(subtle->property("leftPadding").toInt(), 10);
    }

    void breakpointsStepWithTheColumnWidth_data() {
        QTest::addColumn<int>("width");
        QTest::addColumn<int>("poster");
        QTest::addColumn<int>("continueCard");
        QTest::addColumn<int>("gutter");
        QTest::addColumn<int>("hero");
        QTest::addColumn<int>("heroTitle");

        QTest::newRow("narrow") << 900 << 132 << 268 << 24 << 344 << 36;
        QTest::newRow("just under medium") << 1099 << 132 << 268 << 24 << 344 << 36;
        QTest::newRow("medium") << 1100 << 148 << 300 << 30 << 400 << 40;
        QTest::newRow("just under wide") << 1499 << 148 << 300 << 30 << 400 << 40;
        QTest::newRow("wide") << 1500 << 168 << 336 << 36 << 470 << 46;
    }

    void breakpointsStepWithTheColumnWidth() {
        QFETCH(int, width);
        const std::unique_ptr<QObject> breakpoints = create("Breakpoints {}");
        QVERIFY(breakpoints);
        breakpoints->setProperty("width", width);
        QTEST(breakpoints->property("posterWidth").toInt(), "poster");
        QTEST(breakpoints->property("continueWidth").toInt(), "continueCard");
        QTEST(breakpoints->property("gutter").toInt(), "gutter");
        QTEST(breakpoints->property("heroHeight").toInt(), "hero");
        QTEST(breakpoints->property("heroTitleSize").toInt(), "heroTitle");
    }

    void gridColumnsShareTheWholeRow_data() {
        QTest::addColumn<int>("width");
        QTest::addColumn<int>("minimum");
        QTest::addColumn<int>("gap");
        QTest::addColumn<int>("columns");
        QTest::addColumn<int>("itemWidth");

        QTest::newRow("six with gaps") << 1152 << 148 << 22 << 6 << 173;
        QTest::newRow("exact fit") << 6 * 132 + 5 * 4 << 132 << 4 << 6 << 132;
        QTest::newRow("one pixel short of a column") << 6 * 132 + 5 * 4 - 1 << 132 << 4 << 5 << 159;
        QTest::newRow("no gap") << 1000 << 320 << 0 << 3 << 333;
        QTest::newRow("narrower than one cell") << 100 << 132 << 22 << 1 << 100;
    }

    void gridColumnsShareTheWholeRow() {
        QFETCH(int, width);
        QFETCH(int, minimum);
        QFETCH(int, gap);

        const std::unique_ptr<QObject> grid =
            create("FillGrid { minimumCellWidth: 1; itemHeight: 10; delegate: Item {} }");
        QVERIFY(grid);
        grid->setProperty("minimumCellWidth", minimum);
        grid->setProperty("columnGap", gap);
        grid->setProperty("width", width);
        QTEST(grid->property("columns").toInt(), "columns");
        QTEST(grid->property("itemWidth").toInt(), "itemWidth");
        // The cells and the gaps between them never run past the row.
        const int columns = grid->property("columns").toInt();
        QVERIFY(columns * grid->property("itemWidth").toInt() + (columns - 1) * gap <= width);
    }

    void contextMenuStaysInsideTheWindow_data() {
        QTest::addColumn<int>("anchor");
        QTest::addColumn<int>("extent");
        QTest::addColumn<int>("available");
        QTest::addColumn<int>("placed");

        QTest::newRow("fits after the pointer") << 100 << 200 << 1000 << 100;
        QTest::newRow("just fits") << 792 << 200 << 1000 << 792;
        QTest::newRow("flips to the other side") << 900 << 200 << 1000 << 700;
        QTest::newRow("fits on neither side") << 100 << 200 << 250 << 42;
        QTest::newRow("larger than the window") << 50 << 400 << 300 << 8;
    }

    void contextMenuStaysInsideTheWindow() {
        QFETCH(int, anchor);
        QFETCH(int, extent);
        QFETCH(int, available);

        const std::unique_ptr<QObject> menu = create("ContextMenu {}");
        QVERIFY(menu);
        QVariant placed;
        QVERIFY(QMetaObject::invokeMethod(menu.get(), "placeOnAxis", Q_RETURN_ARG(QVariant, placed),
                                          Q_ARG(QVariant, anchor), Q_ARG(QVariant, extent),
                                          Q_ARG(QVariant, available)));
        QTEST(placed.toInt(), "placed");
    }

    void contextMenuDropsStraySeparators() {
        const std::unique_ptr<QObject> menu = create(R"(ContextMenu {
            function count(list) { return tidy(list).length }
            readonly property int both: count([{ separator: true }, { label: 'A' },
                { separator: true }, { separator: true }, { label: 'B' }, { separator: true }])
            readonly property int none: count([{ separator: true }, { separator: true }])
        })");
        QVERIFY(menu);
        // A, one separator, B.
        QCOMPARE(menu->property("both").toInt(), 3);
        QCOMPARE(menu->property("none").toInt(), 0);
    }

    void dialogsWaitTheirTurn() {
        const std::unique_ptr<QObject> host = create(R"(DialogHost {
            width: 800
            height: 600
            property var answers: []
            function ask(title) {
                show({ title: title, body: '', primary: 'Yes', close: 'No' },
                     confirmed => { answers = answers.concat([title + ':' + confirmed]) })
            }
        })");
        QVERIFY(host);
        QVERIFY(!host->property("active").toBool());

        QVERIFY(QMetaObject::invokeMethod(host.get(), "ask", Q_ARG(QVariant, u"first"_s)));
        QVERIFY(QMetaObject::invokeMethod(host.get(), "ask", Q_ARG(QVariant, u"second"_s)));
        QVERIFY(host->property("active").toBool());
        QCOMPARE(host->property("current").toMap().value(u"options"_s).toMap().value(u"title"_s),
                 QVariant(u"first"_s));

        // Answering twice counts once: the second press lands on a closing
        // dialog.
        QVERIFY(QMetaObject::invokeMethod(host.get(), "finish", Q_ARG(QVariant, true)));
        QVERIFY(QMetaObject::invokeMethod(host.get(), "finish", Q_ARG(QVariant, false)));
        QTRY_COMPARE(host->property("answers").toStringList(), QStringList{u"first:true"_s});
        QVERIFY(host->property("active").toBool());

        QVERIFY(QMetaObject::invokeMethod(host.get(), "finish", Q_ARG(QVariant, false)));
        QTRY_COMPARE(host->property("answers").toStringList(),
                     (QStringList{u"first:true"_s, u"second:false"_s}));
        QVERIFY(!host->property("active").toBool());
    }

    // A dialog with a field waits for some text, and answers with it.
    void aDialogFieldIsRequiredAndAnswered() {
        const std::unique_ptr<QObject> host = create(R"(DialogHost {
            width: 800
            height: 600
            property var answers: []
            function ask() {
                show({ title: 'Link', body: '', primary: 'Save', close: 'Cancel',
                       field: { placeholder: 'Paste', text: '' } },
                     (confirmed, text) => { answers = answers.concat([confirmed + ':' + text]) })
            }
        })");
        QVERIFY(host);
        QVERIFY(QMetaObject::invokeMethod(host.get(), "ask"));
        auto* const field = host->findChild<QObject*>(u"dialogField"_s);
        QVERIFY(field != nullptr);
        QVERIFY(!host->property("canConfirm").toBool());
        // Nothing entered: the primary answer is refused and the dialog stays.
        QVERIFY(QMetaObject::invokeMethod(host.get(), "finish", Q_ARG(QVariant, true)));
        QTest::qWait(150);
        QVERIFY(host->property("answers").toStringList().isEmpty());
        QVERIFY(host->property("active").toBool());

        field->setProperty("text", u"  https://a.test/manifest.json "_s);
        QVERIFY(host->property("canConfirm").toBool());
        QVERIFY(QMetaObject::invokeMethod(host.get(), "finish", Q_ARG(QVariant, true)));
        QTRY_COMPARE(host->property("answers").toStringList(),
                     QStringList{u"true:  https://a.test/manifest.json "_s});
        QVERIFY(!host->property("active").toBool());

        // The next one starts empty.
        QVERIFY(QMetaObject::invokeMethod(host.get(), "ask"));
        QCOMPARE(field->property("text").toString(), QString());
    }

    // Two dialogs one after the other: once the last closes, the keyboard
    // is back where it was before the first, not on a closed dialog.
    void focusReturnsToThePageAfterQueuedDialogs() {
        const std::unique_ptr<QObject> object = create(R"(Window {
            width: 600
            height: 400
            visible: true
            property alias host: dialogs
            property alias page: pageItem
            FocusScope {
                id: pageItem
                anchors.fill: parent
                focus: true
            }
            DialogHost {
                id: dialogs
                anchors.fill: parent
                function ask() { show({ title: 'T', body: '', close: 'Close' }, null) }
            }
        })");
        auto* const window = qobject_cast<QQuickWindow*>(object.get());
        QVERIFY(window != nullptr);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QObject* const host = window->property("host").value<QObject*>();
        auto* const page = window->property("page").value<QQuickItem*>();
        QVERIFY(host != nullptr && page != nullptr);
        QTRY_VERIFY(page->hasActiveFocus());

        QVERIFY(QMetaObject::invokeMethod(host, "ask"));
        QVERIFY(QMetaObject::invokeMethod(host, "ask"));
        QVERIFY(!page->hasActiveFocus());
        QVERIFY(QMetaObject::invokeMethod(host, "finish", Q_ARG(QVariant, false)));
        QTRY_VERIFY(host->property("active").toBool() && !host->property("closing").toBool());
        QVERIFY(QMetaObject::invokeMethod(host, "finish", Q_ARG(QVariant, false)));
        QTRY_VERIFY(!host->property("active").toBool());
        QTRY_VERIFY(page->hasActiveFocus());
    }

    void dismissAnswersEveryDialogWithFalse() {
        const std::unique_ptr<QObject> host = create(R"(DialogHost {
            property int refused: 0
            function ask() {
                show({ title: 'T', body: '', close: 'Close' },
                     confirmed => { if (!confirmed) refused += 1 })
            }
        })");
        QVERIFY(host);
        QVERIFY(QMetaObject::invokeMethod(host.get(), "ask"));
        QVERIFY(QMetaObject::invokeMethod(host.get(), "ask"));
        QVERIFY(QMetaObject::invokeMethod(host.get(), "dismiss"));
        QCOMPARE(host->property("refused").toInt(), 2);
        QVERIFY(!host->property("active").toBool());
    }

    void artFallsBackSourceByAddress() {
        const std::unique_ptr<QObject> art = create("ArtImage { width: 100; height: 150 }");
        QVERIFY(art);
        QCOMPARE(art->property("current").toString(), QString());

        art->setProperty("fallback", u"https://example.org/b.jpg"_s);
        QCOMPARE(art->property("current").toString(), u"https://example.org/b.jpg"_s);

        // A TMDB original is asked for at the card's size: 100 px is 100
        // device pixels here, which the 154 px copy covers.
        art->setProperty("source", u"https://image.tmdb.org/t/p/original/a.jpg"_s);
        QCOMPARE(art->property("current").toString(), u"https://image.tmdb.org/t/p/w154/a.jpg"_s);

        // One failure moves on to the add-on's own link, two to the
        // fallback, three to the placeholder; a new picture starts again
        // from its own address.
        art->setProperty("failures", 1);
        QCOMPARE(art->property("current").toString(),
                 u"https://image.tmdb.org/t/p/original/a.jpg"_s);
        art->setProperty("failures", 2);
        QCOMPARE(art->property("current").toString(), u"https://example.org/b.jpg"_s);
        art->setProperty("failures", 3);
        QCOMPARE(art->property("current").toString(), QString());
        art->setProperty("source", u"https://example.org/c.jpg"_s);
        QCOMPARE(art->property("failures").toInt(), 0);
        QCOMPARE(art->property("current").toString(), u"https://example.org/c.jpg"_s);
    }

    // A search result's metahub poster (small) and its metahub fallback
    // (medium) both size to the small poster. Each address is tried once,
    // so a dead poster fails on to the placeholder instead of waiting on a
    // repeat of the address that already failed.
    void artTriesEachAddressOnce() {
        const std::unique_ptr<QObject> art = create("ArtImage { width: 100; height: 150 }");
        QVERIFY(art);
        const QString small = u"https://images.metahub.space/poster/small/tt1/img"_s;
        const QString medium = u"https://images.metahub.space/poster/medium/tt1/img"_s;
        art->setProperty("source", small);
        art->setProperty("fallback", medium);
        QCOMPARE(art->property("sources").toStringList(), QStringList({small, medium}));

        art->setProperty("failures", 1);
        QCOMPARE(art->property("current").toString(), medium);
        art->setProperty("failures", 2);
        QCOMPARE(art->property("current").toString(), QString());
    }

    // Where artwork is said to be drawn by the picture shaders, they are in
    // the build: a missing one would leave every picture blank, not soft.
    void exactArtworkHasItsShaders() {
        const auto object = create("QtObject { readonly property bool exact: Artwork.exact }");
        QVERIFY(object);
        const bool exact = object->property("exact").toBool();
#if defined(Q_OS_WIN) || defined(Q_OS_LINUX)
        QVERIFY(exact);
#endif
        if (!exact) {
            QSKIP("Artwork is drawn through layers on this platform.");
        }
        for (const auto* name : {"rounded_picture", "backdrop", "inked_picture", "card_progress",
                                 "glass_tint", "glass_frost"}) {
            const auto path = u":/qt/qml/Halo/Ui/shaders/"_s + QLatin1StringView(name) + u".frag.qsb"_s;
            QVERIFY2(QFile::exists(path), qPrintable(path));
        }
    }

    void monoTextRendering_data() {
        QTest::addColumn<QByteArray>("font");
        QTest::addColumn<int>("renderType");
        constexpr int native = 1;  // Text.NativeRendering
        constexpr int curve = 2;   // Text.CurveRendering
#if defined(Q_OS_WIN)
        constexpr int smallBold = 0;  // Text.QtRendering
#else
        constexpr int smallBold = native;
#endif
        QTest::newRow("caption 12px") << QByteArray("font.pixelSize: 12") << native;
        QTest::newRow("body 14px") << QByteArray("font.pixelSize: 14") << native;
        QTest::newRow("history badge")
            << QByteArray("font.pixelSize: 11; font.weight: Font.Bold") << smallBold;
        QTest::newRow("kicker") << QByteArray("font.pixelSize: 12; font.bold: true") << smallBold;
        QTest::newRow("medium") << QByteArray("font.pixelSize: 14; font.weight: Font.Medium")
                                << native;
        QTest::newRow("semibold") << QByteArray("font.pixelSize: 14; font.weight: Font.DemiBold")
                                  << smallBold;
        QTest::newRow("bold 19px")
            << QByteArray("font.pixelSize: 19; font.weight: Font.Bold") << smallBold;
        QTest::newRow("section title 20px")
            << QByteArray("font.pixelSize: 20; font.weight: Font.DemiBold") << curve;
        QTest::newRow("15pt is 20px") << QByteArray("font.pointSize: 15") << curve;
        QTest::newRow("9pt is 12px") << QByteArray("font.pointSize: 9") << native;
    }

    void monoTextRendering() {
        QFETCH(QByteArray, font);
        QFETCH(int, renderType);
        // Raised, in a clear colour, for grayscale in place of ClearType on
        // Windows; elsewhere the desktop's own antialiasing.
#if defined(Q_OS_WIN)
        constexpr int style = 2;  // Text.Raised
#else
        constexpr int style = 0;  // Text.Normal
#endif
        const auto text =
            create("AppText { text: 'Halo'; font.family: 'JetBrains Mono'; " + font + " }");
        QVERIFY(text);
        QCOMPARE(text->property("renderType").toInt(), renderType);
        QCOMPARE(text->property("style").toInt(), style);
        QCOMPARE(text->property("styleColor").value<QColor>().alpha(), 0);
    }

#if defined(Q_OS_WIN)
    void segoeUsesIntermediateWeights() {
        QTest::failOnWarning(QRegularExpression(u"Binding loop detected"_s));
        const auto text = create(R"(AppText {
            property int requestedWeight: Font.DemiBold
            property string requestedFamily: "Segoe UI Variable Display"
            font.pixelSize: 24
            font.family: requestedFamily
            font.weight: requestedWeight
        })");
        QVERIFY(text);
        const QFont::Tag weightAxis("wght");
        const auto font = [&text] {
            return text->property("font").value<QFont>();
        };
        constexpr int native = 1;  // Text.NativeRendering
        constexpr int curve = 2;   // Text.CurveRendering
        for (const QString& family :
             {u"Segoe UI Variable Display"_s, u"Segoe UI Variable Text"_s}) {
            text->setProperty("requestedFamily", family);
            text->setProperty("requestedWeight", static_cast<int>(QFont::Medium));
            QCOMPARE(font().variableAxisValue(weightAxis), 500.0f);
            QCOMPARE(text->property("renderType").toInt(), curve);
            text->setProperty("requestedWeight", static_cast<int>(QFont::DemiBold));
            QCOMPARE(font().variableAxisValue(weightAxis), 600.0f);
            QCOMPARE(text->property("renderType").toInt(), native);
            if (QFontDatabase::families().contains(family)) {
                QCOMPARE(QFontInfo(font()).weight(), QFont::DemiBold);
            }
        }
        text->setProperty("requestedWeight", static_cast<int>(QFont::Bold));
        QVERIFY(!font().isVariableAxisSet(weightAxis));
        QCOMPARE(font().weight(), QFont::Bold);
        QCOMPARE(text->property("renderType").toInt(), native);
        text->setProperty("requestedWeight", static_cast<int>(QFont::Normal));
        QVERIFY(!font().isVariableAxisSet(weightAxis));
        QCOMPARE(text->property("renderType").toInt(), curve);
        text->setProperty("requestedWeight", static_cast<int>(QFont::DemiBold));
        text->setProperty("requestedFamily", u"JetBrains Mono"_s);
        QVERIFY(!font().isVariableAxisSet(weightAxis));
        QCOMPARE(text->property("renderType").toInt(), curve);
    }
#endif
};

QTEST_MAIN(MetricsTest)
#include "tst_metrics.moc"
