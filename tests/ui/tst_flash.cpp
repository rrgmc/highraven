// A click on a box of the session counts: its sessions flash in the lists.
#include "InMemorySessionPanelFixture.h"
#include "support/VirtualTime.h"
#include "ui/rows/CountsBoard.h"
#include "ui/rows/SessionColumnView.h"
#include "ui/rows/SessionColumns.h"

#include <QJsonArray>
#include <QSignalSpy>

#include <algorithm>
#include <chrono>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;
using Shape = CountsBoard::Placed::Shape;

class FlashTest : public InMemorySessionPanelFixture
{
    Q_OBJECT

public:
    static void initMain() { VirtualTime::installForGui(); }

private slots:
    void init()
    {
        InMemorySessionPanelFixture::setUp({});
        busymotion::setOn(true);
    }

    void cleanup()
    {
        counts.reset();
        InMemorySessionPanelFixture::panel.reset();
        InMemorySessionPanelFixture::live.reset();
    }

    void theSessionsOfABox()
    {
        begin({{"group", QJsonArray{"project", "state"}}});
        const QImage before = rowOf(one);
        QSignalSpy picked(sessions(), &SessionListPanel::selectedSessionPicked);
        click(Shape::Box, "Needs input");
        QCOMPARE(flashing(*list()), QStringList{"First"});
        m_time.advance(400ms); // the first of the two is at its strongest
        QVERIFY(rowOf(one) != before);
        m_time.advance(2s);
        QVERIFY(flashing(*list()).isEmpty());
        QCOMPARE(rowOf(one), before);
        // It selects nothing.
        QCOMPARE(picked.size(), 0);
        QVERIFY(sessions()->selectedSession().isEmpty());
    }

    void aNameHasAllOfItsBoxes()
    {
        begin({{"group", QJsonArray{"project", "state"}}});
        click(Shape::Name, "example/shop");
        QCOMPARE(flashing(*list()), (QStringList{"First", "Second"}));
        // The next one takes its place.
        click(Shape::Name, "example/site");
        QCOMPARE(flashing(*list()), QStringList{"Third"});
    }

    // Its column is a group in no row of the counts.
    void aColumnOfATable()
    {
        begin({{"group", QJsonArray{"machine", "project"}}, {"view", "table"}});
        click(Shape::Column, "example/shop");
        QCOMPARE(flashing(*list()), (QStringList{"First", "Second"}));
    }

    void allSessions()
    {
        begin({{"group", QJsonArray()}});
        click(Shape::Box, "All sessions");
        QCOMPARE(flashing(*list()).size(), 3);
    }

    // The heading of a collapsed group stands for what is in it.
    void aCollapsedGroup()
    {
        begin({{"group", QJsonArray{"state"}}},
              {{"collapsed", QJsonArray{"project=example%2Fshop"}}});
        click(Shape::Box, "Needs input");
        QCOMPARE(flashing(*list()), QStringList{"example/shop"});
    }

    // The filter of the counts decides, and a list flashes only what it has.
    void filters()
    {
        begin({{"group", QJsonArray()}, {"filter", only("example/shop")}},
              {{"filter", only("example/site")}});
        click(Shape::Box, "All sessions");
        QVERIFY(flashing(*list()).isEmpty());
        panel->setSettings({});
        click(Shape::Box, "All sessions");
        QCOMPARE(flashing(*list()), (QStringList{"First", "Second"}));
    }

    void columnsToo()
    {
        begin({{"group", QJsonArray{"project"}}}, {{"group_view", "columns"}});
        click(Shape::Box, "example/site");
        QStringList all;
        for (const SessionColumnView *view :
             panel->findChild<SessionColumns *>("sessionColumns")->columns())
            all << flashing(*view);
        QCOMPARE(all, QStringList{"Third"});
    }

    // With less motion the color stands still, and goes as well.
    void withLessMotion()
    {
        begin({{"group", QJsonArray{"state"}}});
        const QImage before = rowOf(one);
        busymotion::setOn(false);
        click(Shape::Box, "Needs input");
        const QImage first = rowOf(one);
        QVERIFY(first != before);
        m_time.advance(600ms);
        QCOMPARE(rowOf(one), first);
        m_time.advance(2s);
        QCOMPARE(rowOf(one), before);
    }

private:
    void begin(const QJsonObject &counted, const QJsonObject &settings = {})
    {
        start(settings);
        counts = live->make("counts", counted);
        counts->resize(700, 300);
        counts->show();
        QVERIFY(waitForWindowExposed(counts.get()));
    }
    void click(Shape shape, const QString &label) const
    {
        const auto *board = counts->findChild<CountsBoard *>("countsBoard");
        const auto &items = board->arranged().items;
        const auto item = std::ranges::find_if(items, [&](const CountsBoard::Placed &placed) {
            return placed.shape == shape && placed.group.label == label;
        });
        QVERIFY(item != items.end());
        const QPoint middle = item->rect.center();
        QWidget *box = board->widget()->childAt(middle);
        QVERIFY(box);
        QTest::mouseClick(box, Qt::LeftButton, Qt::NoModifier,
                          box->mapFrom(board->widget(), middle));
    }
    // The texts of the rows.
    static QStringList flashing(const RowListView &view)
    {
        const auto *model = qobject_cast<const RowModel *>(view.model());
        QStringList texts;
        for (int row = 0; row < model->rowCount(); ++row) {
            if (view.isFlashing(model->keyAt(row)))
                texts << model->index(row, 0).data().toString();
        }
        texts.sort();
        return texts;
    }
    QImage rowOf(const std::unique_ptr<Script> &script) const
    {
        const auto *model = qobject_cast<const RowModel *>(list()->model());
        const QModelIndex index = model->index(model->rowOf(script->key()));
        return list()->viewport()->grab(list()->visualRect(index)).toImage();
    }
    static QJsonObject only(const QString &project)
    {
        return {{"project", QJsonObject{{"include", QJsonArray{project}}}}};
    }

    std::unique_ptr<PanelWidget> counts;
    VirtualTime &m_time = VirtualTime::get();
};

QTEST_MAIN(FlashTest)
#include "tst_flash.moc"
