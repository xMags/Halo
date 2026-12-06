#include "models/EntryListModel.h"

#include <QAbstractItemModelTester>
#include <QSignalSpy>
#include <QTest>

using halo::app::EntryListModel;
using Qt::Literals::StringLiterals::operator""_s;

namespace {

QVariantMap entry(const QString& id, double progress = 0.0) {
    return {{u"jobId"_s, id}, {u"progress"_s, progress}};
}

QStringList ids(const EntryListModel& model) {
    QStringList found;
    for (int row = 0; row < model.rowCount(); ++row) {
        found.append(
            model.index(row).data(EntryListModel::EntryRole).toMap().value(u"jobId"_s).toString());
    }
    return found;
}

}  // namespace

class EntryListTest : public QObject {
    Q_OBJECT

private slots:
    void progressChangesARowInPlace() {
        EntryListModel model(u"jobId"_s);
        QAbstractItemModelTester tester(&model,
                                        QAbstractItemModelTester::FailureReportingMode::QtTest);
        model.setEntries({entry(u"a"_s), entry(u"b"_s)});
        QSignalSpy changed(&model, &QAbstractItemModel::dataChanged);
        QSignalSpy reset(&model, &QAbstractItemModel::modelReset);
        QSignalSpy inserted(&model, &QAbstractItemModel::rowsInserted);
        QSignalSpy removed(&model, &QAbstractItemModel::rowsRemoved);

        model.setEntries({entry(u"a"_s, 0.5), entry(u"b"_s)});
        QCOMPARE(changed.count(), 1);
        QCOMPARE(changed.first().at(0).toModelIndex().row(), 0);
        QCOMPARE(reset.count() + inserted.count() + removed.count(), 0);

        // Nothing new: nothing said.
        model.setEntries({entry(u"a"_s, 0.5), entry(u"b"_s)});
        QCOMPARE(changed.count(), 1);
    }

    void rowsComeGoAndMoveByTheirKey() {
        EntryListModel model(u"jobId"_s);
        QAbstractItemModelTester tester(&model,
                                        QAbstractItemModelTester::FailureReportingMode::QtTest);
        QSignalSpy count(&model, &EntryListModel::countChanged);
        model.setEntries({entry(u"a"_s), entry(u"b"_s), entry(u"c"_s)});
        QCOMPARE(ids(model), (QStringList{u"a"_s, u"b"_s, u"c"_s}));
        QCOMPARE(count.count(), 1);

        QSignalSpy reset(&model, &QAbstractItemModel::modelReset);
        model.setEntries({entry(u"c"_s), entry(u"d"_s), entry(u"a"_s)});
        QCOMPARE(ids(model), (QStringList{u"c"_s, u"d"_s, u"a"_s}));
        QCOMPARE(reset.count(), 0);

        model.setEntries({});
        QCOMPARE(model.count(), 0);
    }
};

QTEST_GUILESS_MAIN(EntryListTest)
#include "tst_entry_list.moc"
