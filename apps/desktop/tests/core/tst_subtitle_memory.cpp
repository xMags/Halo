#include "subtitles/SubtitleMemory.h"

#include <QList>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>

#include <optional>

using namespace halo::core;
using Qt::Literals::StringLiterals::operator""_s;

class SubtitleMemoryTest : public QObject {
    Q_OBJECT

private:
    QTemporaryDir dir_;

    QSettings settings(const QString& name) const {
        return QSettings(dir_.filePath(name), QSettings::IniFormat);
    }

private slots:
    void initTestCase() { QVERIFY(dir_.isValid()); }

    void nothingIsRememberedUntilAChoiceIsMade() {
        QSettings store = settings(u"a.ini"_s);
        const SubtitleMemory memory(store);
        QVERIFY(!memory.choice(u"tt1"_s, u"movie:tt1"_s).has_value());
    }

    void aChoiceComesBackForTheVideoAndForTheNextEpisode() {
        QSettings store = settings(u"b.ini"_s);
        SubtitleMemory memory(store);
        SubtitleChoice choice;
        choice.kind = SubtitleChoice::Kind::External;
        choice.language = u"eng"_s;
        choice.subtitleId = u"42"_s;
        memory.remember(u"tt1:1:1"_s, u"series:tt1"_s, choice);

        const auto exact = memory.choice(u"tt1:1:1"_s, u"series:tt1"_s);
        QVERIFY(exact.has_value());
        QCOMPARE(exact->kind, SubtitleChoice::Kind::External);
        QCOMPARE(exact->subtitleId, u"42"_s);
        // Another episode of the same series falls back to the series' choice.
        const auto carried = memory.choice(u"tt1:1:2"_s, u"series:tt1"_s);
        QVERIFY(carried.has_value());
        QCOMPARE(carried->language, u"eng"_s);
        // Another title has none.
        QVERIFY(!memory.choice(u"tt9"_s, u"movie:tt9"_s).has_value());
    }

    void theVideosOwnChoiceBeatsTheTitlesAndSurvivesARestart() {
        {
            QSettings store = settings(u"c.ini"_s);
            SubtitleMemory memory(store);
            SubtitleChoice english;
            english.kind = SubtitleChoice::Kind::Embedded;
            english.language = u"eng"_s;
            english.trackName = u"English SDH"_s;
            memory.remember(u"tt1:1:1"_s, u"series:tt1"_s, english);
            SubtitleChoice off;
            off.kind = SubtitleChoice::Kind::Off;
            memory.remember(u"tt1:1:2"_s, u"series:tt1"_s, off);
        }
        QSettings store = settings(u"c.ini"_s);
        const SubtitleMemory memory(store);
        // The latest write to the title key was Off, but episode 1 keeps its own.
        QCOMPARE(memory.choice(u"tt1:1:1"_s, u"series:tt1"_s)->trackName, u"English SDH"_s);
        QCOMPARE(memory.choice(u"tt1:1:2"_s, u"series:tt1"_s)->kind, SubtitleChoice::Kind::Off);
        QCOMPARE(memory.choice(u"tt1:1:3"_s, u"series:tt1"_s)->kind, SubtitleChoice::Kind::Off);
    }

    void thePastTheLimitTheOldestGo() {
        QSettings store = settings(u"d.ini"_s);
        SubtitleMemory memory(store);
        SubtitleChoice choice;
        choice.kind = SubtitleChoice::Kind::External;
        for (int index = 0; index < SubtitleMemory::kMaxEntries + 20; ++index) {
            choice.subtitleId = QString::number(index);
            memory.remember(u"v%1"_s.arg(index), QString(), choice);
            QTest::qWait(1);  // distinct timestamps
        }
        QVERIFY(!memory.choice(u"v0"_s, QString()).has_value());
        QVERIFY(
            memory.choice(u"v%1"_s.arg(SubtitleMemory::kMaxEntries + 19), QString()).has_value());
    }

    void damagedStorageIsTreatedAsEmpty() {
        QSettings store = settings(u"e.ini"_s);
        store.setValue(u"player/subtitleChoices"_s, u"{ not json"_s);
        SubtitleMemory memory(store);
        QVERIFY(!memory.choice(u"tt1"_s, u"movie:tt1"_s).has_value());
        SubtitleChoice choice;
        choice.kind = SubtitleChoice::Kind::Off;
        memory.remember(u"tt1"_s, u"movie:tt1"_s, choice);
        QVERIFY(memory.choice(u"tt1"_s, u"movie:tt1"_s).has_value());
    }

    void aSharedTrackNameNeverRestoresAnotherLanguage() {
        const QList<FileSubtitle> tracks{{3, u"eng"_s, u"Full"_s},
                                         {4, u"fre"_s, u"Full"_s},
                                         {5, u"fre"_s, u"Forced"_s}};
        SubtitleChoice french;
        french.kind = SubtitleChoice::Kind::Embedded;
        french.language = u"fre"_s;
        french.trackName = u"Full"_s;
        QCOMPARE(findRememberedFileSubtitle(french, tracks), std::optional<int>(4));
        // Its name gone from this release: the first track in its language.
        french.trackName = u"SDH"_s;
        QCOMPARE(findRememberedFileSubtitle(french, tracks), std::optional<int>(4));
        // No language kept: the name alone.
        SubtitleChoice named;
        named.kind = SubtitleChoice::Kind::Embedded;
        named.trackName = u"Forced"_s;
        QCOMPARE(findRememberedFileSubtitle(named, tracks), std::optional<int>(5));
        // A language the file lacks: nothing.
        SubtitleChoice german;
        german.kind = SubtitleChoice::Kind::Embedded;
        german.language = u"ger"_s;
        german.trackName = u"Full"_s;
        QCOMPARE(findRememberedFileSubtitle(german, tracks), std::nullopt);
    }

    void twoAddOnsMayGiveTheSameIdToDifferentSubtitles() {
        const QList<OfferedSubtitle> offered{{u"addon.one"_s, u"123"_s},
                                             {u"addon.two"_s, u"123"_s}};
        QVERIFY(addonSubtitleKey(offered.at(0)) != addonSubtitleKey(offered.at(1)));
        QCOMPARE(findRememberedSubtitle(addonSubtitleKey(offered.at(1)), offered),
                 std::optional<qsizetype>(1));
        QCOMPARE(findRememberedSubtitle(addonSubtitleKey(offered.at(0)), offered),
                 std::optional<qsizetype>(0));
    }

    void aBareIdRememberedEarlierFindsOnlyAnUnsharedSubtitle() {
        const QList<OfferedSubtitle> shared{{u"addon.one"_s, u"123"_s},
                                            {u"addon.two"_s, u"123"_s},
                                            {u"addon.two"_s, u"456"_s}};
        QCOMPARE(findRememberedSubtitle(u"456"_s, shared), std::optional<qsizetype>(2));
        QCOMPARE(findRememberedSubtitle(u"123"_s, shared), std::nullopt);
        QCOMPARE(findRememberedSubtitle(u"789"_s, shared), std::nullopt);
        QCOMPARE(findRememberedSubtitle(QString(), shared), std::nullopt);
    }
};

QTEST_MAIN(SubtitleMemoryTest)
#include "tst_subtitle_memory.moc"
