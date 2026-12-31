// The panel with the computers, over a board in memory.
#include "InMemoryPanels.h"
#include "support/VirtualTime.h"
#include "ui/data/ComputersModel.h"
#include "ui/panels/ComputersPanel.h"
#include "ui/rows/ComputersDelegate.h"
#include "ui/sessions/ValueChip.h"
#include "ui/style/MessageView.h"

#include <QAccessible>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QJsonArray>
#include <QLabel>
#include <QPushButton>
#include <QToolButton>

#include <algorithm>
#include <memory>
#include <vector>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

class ComputersPanelTest : public QObject
{
    Q_OBJECT

public:
    static void initMain() { VirtualTime::installForGui(); }

private slots:
    void initTestCase() { QApplication::setStyle(new AppStyle); }

    void init()
    {
        live = std::make_unique<InMemoryPanels>();
        QVERIFY(live->connect());
        QCOMPARE(live->data().machineLoadsState(), CollectorData::PartState::Loaded);
        open();
    }
    void cleanup()
    {
        panel.reset();
        live.reset();
    }

    void aLineForEachComputer()
    {
        show({computer(u"desktop"_s, 7, 61), computer(u"laptop"_s, 84, 97)});
        QCOMPARE(names(), (QStringList{u"desktop"_s, u"laptop"_s}));
        QCOMPARE(textsOf(0),
                 (QStringList{u"desktop"_s, u"CPU"_s, u"7%"_s, u"Memory"_s, u"61%"_s, u"now"_s}));
        // In words too.
        QCOMPARE(view()->model()->index(1, 0).data(Qt::AccessibleTextRole).toString(),
                 u"laptop: CPU 84%, Memory 97%, read just now"_s);
        const QString toolTip = drawingOf(1).parts.front().toolTip;
        QVERIFY2(toolTip.startsWith("laptop\nCPU: 84%\nMemory: 97%\nRead "_L1),
                 qPrintable(toolTip));
    }

    // As a watcher's reading comes in.
    void followsTheCollector()
    {
        live->board().loads().take({.cpu = 7, .memory = 61}, 1, u"laptop"_s);
        QCOMPARE(names(), QStringList{u"laptop"_s});
        live->board().loads().take({.cpu = 8, .memory = 61}, 1, u"laptop"_s);
        QCOMPARE(model().rowCount(), 1);
        QVERIFY(textsOf(0).contains(u"8%"_s));
        live->board().loads().forget(1);
        QCOMPARE(model().rowCount(), 0);
    }

    // The color says nothing alone, as in the usage of the accounts.
    void oneThatIsNearlyFull()
    {
        panel->setSettings({{"view"_L1, "bars"_L1}});
        show({computer(u"a"_s, 79, 80), computer(u"b"_s, 95, 0)});
        const auto check = [this](int row, int at, int share, const QColor &color, Look look) {
            const std::vector<RowPart> bars = partsOf(row, RowPart::Kind::Meter);
            QCOMPARE(bars.size(), size_t(2));
            QCOMPARE(bars.at(size_t(at)).share, share / 100.0);
            QCOMPARE(bars.at(size_t(at)).color, color);
            QCOMPARE(textOf(row, u"%1%"_s.arg(share)).look, look);
        };
        check(0, 0, 79, rowcolors::busy, Look::Plain);
        check(0, 1, 80, rowcolors::attention, Look::Strong);
        check(1, 0, 95, rowcolors::bad, Look::Strong);
        check(1, 1, 0, rowcolors::busy, Look::Plain);
    }

    // It stopped telling while the panel is open.
    void anOldReading()
    {
        MachineLoad gone = computer(u"laptop"_s, 7, 61);
        gone.takenAt = currentTime() - 90s;
        show({gone});
        QVERIFY(!drawingOf(0).isFaded);
        QCOMPARE(textsOf(0).last(), u"1 min"_s);
        VirtualTime::get().advance(60s);
        QVERIFY(drawingOf(0).isFaded);
        QCOMPARE(textsOf(0).last(), u"2 min"_s);
        QVERIFY(drawingOf(0).parts.front().toolTip.endsWith("It has sent nothing since."_L1));
        VirtualTime::get().advance(3h);
        QCOMPARE(textsOf(0).last(), u"3 h"_s);
        // It is back.
        show({computer(u"laptop"_s, 7, 61)});
        QVERIFY(!drawingOf(0).isFaded);
    }

    // Nothing that is not known looks like a number.
    void whatIsNotKnown()
    {
        panel->setSettings({{"view"_L1, "bars"_L1}});
        MachineLoad half = computer(u"laptop"_s, 0, 61);
        half.cpu.reset();
        show({half});
        QCOMPARE(textsOf(0), (QStringList{u"laptop"_s, u"CPU"_s, u"unknown"_s, u"Memory"_s,
                                          u"61%"_s, u"now"_s}));
        QCOMPARE(partsOf(0, RowPart::Kind::Meter).size(), size_t(1));
        // Where the word has no room, it is not cut.
        const std::vector<RowPart> narrow = drawingOf(0, 200).parts;
        QVERIFY(std::ranges::find(narrow, u"?"_s, &RowPart::text) != narrow.end());
    }

    // Each share over the last hour, up to now at the right edge.
    void theHistory()
    {
        const Time now = currentTime();
        MachineLoad load = computer(u"laptop"_s, 96, 50);
        load.addToHistory({{.takenAt = now - 1h, .cpu = 0, .memory = 10},
                           {.takenAt = now - 59min, .cpu = 20, .memory = 20},
                           // It told nothing for a while, and then not of the processor.
                           {.takenAt = now - 30min, .cpu = 40, .memory = 30},
                           {.takenAt = now - 29min, .memory = 40},
                           {.takenAt = now - 28min, .cpu = 60, .memory = 50}});
        show({load});
        const std::vector<RowPart> charts = partsOf(0, RowPart::Kind::Chart);
        QCOMPARE(charts.size(), size_t(2));
        QCOMPARE(partsOf(0, RowPart::Kind::Meter).size(), size_t(0));
        QCOMPARE(charts[0].color, rowcolors::bad);
        QCOMPARE(charts[1].color, rowcolors::busy);
        const auto sizes = [](const RowPart &chart) {
            QList<qsizetype> all;
            for (const std::vector<QPointF> &run : chart.runs)
                all << qsizetype(run.size());
            return all;
        };
        QCOMPARE(sizes(charts[0]), (QList<qsizetype>{2, 1, 1, 1}));
        QCOMPARE(sizes(charts[1]), (QList<qsizetype>{2, 3, 1}));
        QCOMPARE(charts[0].runs.front().front(), QPointF(0, 0));
        QCOMPARE(charts[0].runs.back().back(), QPointF(1, 0.96));
        QVERIFY(drawingOf(0).parts.front().toolTip.contains("last hour"_L1));
        // With time it goes to the left, and out.
        VirtualTime::get().advance(30min);
        QCOMPARE(partsOf(0, RowPart::Kind::Chart)[0].runs.front().front(), QPointF(0, 0.4));
        VirtualTime::get().advance(31min);
        QCOMPARE(sizes(partsOf(0, RowPart::Kind::Chart)[0]), QList<qsizetype>());
    }

    // As readings come in, over the connection.
    void theHistoryGrows()
    {
        live->board().loads().take({.cpu = 7, .memory = 61}, 1, u"laptop"_s);
        VirtualTime::get().advance(30s);
        live->setTime(currentTime());
        live->board().loads().take({.cpu = 8, .memory = 61}, 1, u"laptop"_s);
        QCOMPARE(live->data().machineLoads().first().history.size(), 2);
    }

    // The charts are higher than the bars, and a very narrow panel has none.
    void historyOrBars()
    {
        show({computer(u"laptop"_s, 7, 61)});
        const int withCharts = view()->visualRect(model().index(0)).height();
        QCOMPARE(partsOf(0, RowPart::Kind::Chart).size(), size_t(2));
        for (const int width : {1600, 900, 600, 500, 420, 340, 300, 240, 200}) {
            const RowDrawing drawing = drawingOf(0, width);
            for (const RowPart &part : drawing.parts) {
                QVERIFY(part.rect.top() >= 0 && part.rect.bottom() < drawing.height);
                QVERIFY(part.rect.left() >= 0 && part.rect.right() < width);
            }
        }
        QCOMPARE(partsOf(0, RowPart::Kind::Chart, 200).size(), size_t(0));
        panel->setSettings({{"view"_L1, "bars"_L1}});
        QCOMPARE(partsOf(0, RowPart::Kind::Chart).size(), size_t(0));
        QCOMPARE(partsOf(0, RowPart::Kind::Meter).size(), size_t(2));
        QVERIFY(view()->visualRect(model().index(0)).height() < withCharts);
        QCOMPARE(panel->settings().value("view"_L1).toString(), u"bars"_s);
        // Small ones have a chart in a row as low as that of the bars.
        const int withBars = view()->visualRect(model().index(0)).height();
        panel->setSettings({{"view"_L1, "small_history"_L1}});
        QCOMPARE(view()->visualRect(model().index(0)).height(), withBars);
        QCOMPARE(partsOf(0, RowPart::Kind::Chart).size(), size_t(2));
        QCOMPARE(panel->settings().value("view"_L1).toString(), u"small_history"_s);
        // The default is not written.
        panel->setSettings({{"view"_L1, "history"_L1}});
        QCOMPARE(view()->visualRect(model().index(0)).height(), withCharts);
        QVERIFY(!panel->settings().contains("view"_L1));
    }

    // Two computers with one name are two lines.
    void oneNameTwice()
    {
        show({computer(u"laptop"_s, 7, 61), computer(u"laptop"_s, 8, 62)});
        QCOMPARE(model().rowCount(), 2);
        QVERIFY(model().keyAt(0) != model().keyAt(1));
    }

    // The bars get short and go under the name, then they go. Nothing runs into another or out of
    // the panel, and the numbers and the age are always there.
    void narrow()
    {
        panel->setSettings({{"view"_L1, "bars"_L1}});
        show({computer(u"a computer with quite a long name"_s, 100, 100),
              computer(u"laptop"_s, 7, 61)});
        int height = 0;
        bool hadBars = true;
        for (const int width : {1600, 900, 600, 500, 420, 320, 240, 200}) {
            for (int row = 0; row < model().rowCount(); ++row) {
                const RowDrawing drawing = drawingOf(row, width);
                std::vector<RowPart> parts = drawing.parts;
                for (const RowPart &part : parts) {
                    QVERIFY2(part.rect.left() >= 0 && part.rect.right() < width,
                             qPrintable(u"%1 at %2"_s.arg(part.text).arg(width)));
                    QVERIFY(part.rect.bottom() < drawing.height);
                }
                for (size_t i = 0; i < parts.size(); ++i) {
                    for (size_t j = i + 1; j < parts.size(); ++j) {
                        QVERIFY2(
                            !parts[i].rect.intersects(parts[j].rect),
                            qPrintable(
                                u"%1 and %2 at %3"_s.arg(parts[i].text, parts[j].text).arg(width)));
                    }
                }
                const MachineLoad &load = model().at(row)->load;
                for (const QString &text : {load.machine, u"CPU"_s, u"%1%"_s.arg(*load.cpu),
                                            u"%1%"_s.arg(*load.memory), u"now"_s}) {
                    QVERIFY2(std::ranges::find(parts, text, &RowPart::text) != parts.end(),
                             qPrintable(u"%1 at %2"_s.arg(text).arg(width)));
                }
            }
            // The columns are those of every row.
            const std::vector<RowPart> one = partsOf(0, RowPart::Kind::Meter, width);
            const std::vector<RowPart> other = partsOf(1, RowPart::Kind::Meter, width);
            QCOMPARE(one.size(), other.size());
            for (size_t i = 0; i < one.size(); ++i)
                QCOMPARE(one[i].rect, other[i].rect);
            QVERIFY(drawingOf(1, width).height >= height); // once under the name they stay there
            height = drawingOf(1, width).height;
            QVERIFY(hadBars || one.empty());
            hadBars = !one.empty();
        }
        QVERIFY(height > drawingOf(1, 900).height);
        QVERIFY(!hadBars);
    }

    // Those around it narrow it by the machine alone.
    void filters()
    {
        show({computer(u"desktop"_s, 7, 61), computer(u"laptop"_s, 84, 97)});
        const auto only = [](const QString &field, const QString &value) {
            return QJsonObject{{field, QJsonObject{{"include"_L1, QJsonArray{value}}}}};
        };
        const auto *button = qobject_cast<QToolButton *>(panel->headerWidget());
        panel->setOuterFilters(only(u"project"_s, u"nothing"_s), only(u"status"_s, u"failed"_s));
        QCOMPARE(model().rowCount(), 2);
        QVERIFY(!button->toolTip().contains("nothing"_L1));
        panel->setOuterFilters(only(u"machine"_s, u"laptop"_s), {});
        QCOMPARE(names(), QStringList{u"laptop"_s});
        panel->setSettings({{"dashboard_filter"_L1, false}});
        QCOMPARE(model().rowCount(), 2);
        panel->setOuterFilters({}, only(u"machine"_s, u"other"_s));
        QVERIFY2(says().contains("quick filters"_L1), qPrintable(says()));
        panel->setOuterFilters({}, {});
        panel->setSettings({{"filter"_L1, only(u"machine"_s, u"desktop"_s)}});
        QCOMPARE(names(), QStringList{u"desktop"_s});
    }

    // The window offers the computers that have no session too.
    void itsSettings()
    {
        show({computer(u"desktop"_s, 7, 61), computer(u"laptop"_s, 84, 97)});
        SessionFilter ofDashboard;
        ofDashboard.machine.include = {u"laptop"_s};
        panel->setOuterFilters(ofDashboard.toJson(), {});
        panel->setSettings({{"later"_L1, 1}});
        const QSignalSpy told(panel.get(), &PanelWidget::settingsChanged);
        inDialog(u"computersSettingsDialog"_s, [](QWidget *dialog) {
            const auto chips = dialog->findChildren<ValueChip *>();
            QCOMPARE(chips.size(), 2);
            chips.last()->setChoice(ValueChip::Choice::Only);
            dialog->findChild<QCheckBox *>(u"usesDashboardFilter"_s)->setChecked(false);
            auto *view = dialog->findChild<QComboBox *>(u"view"_s);
            QCOMPARE(view->currentText(), u"History"_s);
            view->setCurrentIndex(view->findText(u"Bars"_s));
            dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        });
        panel->edit();
        QCOMPARE(told.size(), 1);
        QCOMPARE(names(), QStringList{u"laptop"_s});
        QCOMPARE(panel->settings(),
                 (QJsonObject{{"later"_L1, 1},
                              {"view"_L1, "bars"_L1},
                              {"filter"_L1,
                               QJsonObject{{"machine"_L1,
                                            QJsonObject{{"include"_L1, QJsonArray{"laptop"_L1}}}}}},
                              {"dashboard_filter"_L1, false}}));
    }

    void anEmptyOneSaysWhy()
    {
        QVERIFY2(says().startsWith("No computer has said yet"_L1), qPrintable(says()));
        live->data().setMachineLoads(CollectorData::PartState::Failed);
        QVERIFY2(says().contains("cannot be loaded"_L1), qPrintable(says()));
        show({computer(u"laptop"_s, 84, 97)});
        QCOMPARE(model().rowCount(), 1);
        QVERIFY(view()->isVisible());
    }

private:
    static MachineLoad computer(const QString &name, int cpu, int memory)
    {
        return {.cpu = cpu, .memory = memory, .machine = name, .takenAt = currentTime()};
    }
    void show(const QList<MachineLoad> &loads)
    {
        live->data().setMachineLoads(CollectorData::PartState::Loaded, loads);
    }
    void open()
    {
        panel = live->make(u"computers"_s);
        panel->resize(700, 300);
        panel->show();
    }
    RowListView *view() const { return panel->findChild<RowListView *>(u"computersList"_s); }
    const ComputersModel &model() const { return *qobject_cast<ComputersModel *>(view()->model()); }
    QStringList names() const
    {
        QStringList names;
        for (int row = 0; row < model().rowCount(); ++row)
            names << model().index(row).data().toString();
        return names;
    }
    RowDrawing drawingOf(int row, int width = 700) const
    {
        const auto *delegate = qobject_cast<RowDelegate *>(view()->itemDelegate());
        return delegate->arrange(model().index(row), width, width, delegate->styleOf(*view()));
    }
    // From left to right, as in one line.
    QStringList textsOf(int row) const
    {
        std::vector<RowPart> parts = drawingOf(row).parts;
        std::ranges::sort(parts, {}, [](const RowPart &part) { return part.rect.left(); });
        QStringList all;
        for (const RowPart &part : parts) {
            if (!part.text.isEmpty())
                all << part.text;
        }
        return all;
    }
    std::vector<RowPart> partsOf(int row, RowPart::Kind kind, int width = 700) const
    {
        std::vector<RowPart> parts = drawingOf(row, width).parts;
        std::erase_if(parts, [kind](const RowPart &part) { return part.kind != kind; });
        return parts;
    }
    RowPart textOf(int row, const QString &text) const
    {
        for (const RowPart &part : drawingOf(row).parts) {
            if (part.text == text)
                return part;
        }
        return {};
    }
    // What stands in place of the list.
    QString says() const
    {
        const auto *message = panel->findChild<MessageView *>(u"emptyPanel"_s);
        if (!message || !message->isVisible())
            return {};
        QStringList all;
        for (const QLabel *label : message->findChildren<QLabel *>())
            all << label->text();
        return all.join(u'\n').trimmed();
    }

    std::unique_ptr<InMemoryPanels> live;
    std::unique_ptr<PanelWidget> panel;
};

QTEST_MAIN(ComputersPanelTest)
#include "tst_computerspanel.moc"
