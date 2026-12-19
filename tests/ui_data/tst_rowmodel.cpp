// What a list tells its view when its rows change.
#include "ui/data/RowModel.h"

#include <QAbstractItemModelTester>
#include <QRandomGenerator>
#include <QSignalSpy>
#include <QTest>

#include <algorithm>

using namespace highraven;

namespace
{

struct Row {
    QString key;
    int value = 0;

    bool operator==(const Row &) const = default;
};

class Model : public RowModelOf<Row>
{
public:
    using RowModelOf::setRows;

    QVariant data(const QModelIndex &index, int role) const override
    {
        const Row *row = at(index);
        return row && role == Qt::DisplayRole ? QVariant(row->value) : QVariant();
    }
};

std::vector<Row> rowsOf(const QString &keys)
{
    std::vector<Row> rows;
    for (const QChar key : keys)
        rows.push_back({QString(key)});
    return rows;
}

} // namespace

class RowModelTest : public QObject
{
    Q_OBJECT

private slots:
    // Whatever changes into whatever, a view that follows the signals ends with the same rows.
    void anyChange()
    {
        Model model;
        const QAbstractItemModelTester tester(
            &model, QAbstractItemModelTester::FailureReportingMode::QtTest);
        QStringList seen;
        const auto keys = [&model](int first, int last) {
            QStringList result;
            for (int row = first; row <= last; ++row)
                result << model.keyAt(row);
            return result;
        };
        connect(&model, &QAbstractItemModel::modelReset, &model,
                [&] { seen = keys(0, model.rowCount() - 1); });
        connect(&model, &QAbstractItemModel::rowsInserted, &model,
                [&](const QModelIndex &, int first, int last) {
                    for (int row = first; row <= last; ++row)
                        seen.insert(row, model.keyAt(row));
                });
        connect(&model, &QAbstractItemModel::rowsRemoved, &model,
                [&](const QModelIndex &, int first, int last) {
                    seen.remove(first, last - first + 1);
                });
        connect(&model, &QAbstractItemModel::rowsMoved, &model,
                [&](const QModelIndex &, int first, int, const QModelIndex &, int to) {
                    seen.move(first, to > first ? to - 1 : to);
                });

        QRandomGenerator random(1);
        for (int round = 0; round < 500; ++round) {
            std::vector<Row> rows;
            for (int i = 0; i < 30; ++i) {
                if (random.bounded(3) > 0)
                    rows.push_back({QString::number(i), int(random.bounded(2))});
            }
            for (int swaps = random.bounded(6); swaps > 0 && !rows.empty(); --swaps) {
                std::swap(rows[random.bounded(quint32(rows.size()))],
                          rows[random.bounded(quint32(rows.size()))]);
            }
            QStringList wanted;
            for (const Row &row : rows)
                wanted << row.key;
            const std::vector<Row> expected = rows;
            model.setRows(std::move(rows));
            QVERIFY(model.rows() == expected);
            QCOMPARE(seen, wanted);
        }
    }

    // A row that goes to the other end is one move, not one for every row between.
    void fewSteps_data()
    {
        QTest::addColumn<QString>("before");
        QTest::addColumn<QString>("after");
        QTest::newRow("to the end") << "abcdefgh" << "bcdefgha";
        QTest::newRow("to the start") << "abcdefgh" << "habcdefg";
        QTest::newRow("down a little") << "abcdefgh" << "acdbefgh";
    }
    void fewSteps()
    {
        QFETCH(QString, before);
        QFETCH(QString, after);
        Model model;
        model.setRows(rowsOf(before));
        const QSignalSpy moved(&model, &QAbstractItemModel::rowsMoved);
        const QSignalSpy changed(&model, &QAbstractItemModel::dataChanged);
        model.setRows(rowsOf(after));
        QVERIFY(model.rows() == rowsOf(after));
        QCOMPARE(moved.size(), 1);
        QCOMPARE(changed.size(), 0);
    }

    void tellsOnlyWhatChanged()
    {
        Model model;
        model.setRows({{"a", 1}, {"b", 1}});
        const QSignalSpy updated(&model, &RowModel::updated);
        const QSignalSpy changed(&model, &QAbstractItemModel::dataChanged);
        model.setRows({{"a", 1}, {"b", 1}});
        QCOMPARE(updated.size(), 0);
        model.setRows({{"a", 1}, {"b", 2}});
        QCOMPARE(updated.size(), 1);
        QCOMPARE(changed.size(), 1);
        QCOMPARE(changed.at(0).at(0).toModelIndex().row(), 1);
        QCOMPARE(model.rowOf("b"), 1);
        QCOMPARE(model.rowOf("c"), -1);
        QVERIFY(model.keyAt(2).isEmpty());
    }

    void manyAtOnceAreAReset()
    {
        Model model;
        const QSignalSpy reset(&model, &QAbstractItemModel::modelReset);
        std::vector<Row> rows;
        for (int i = 0; i < 200; ++i)
            rows.push_back({QString::number(i)});
        model.setRows(rows);
        QCOMPARE(reset.size(), 1);
        std::ranges::reverse(rows);
        model.setRows(rows);
        QCOMPARE(reset.size(), 2);
    }
};

QTEST_GUILESS_MAIN(RowModelTest)
#include "tst_rowmodel.moc"
