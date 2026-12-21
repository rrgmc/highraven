// The registry of panel types, the panels that stand in for missing ones, and what an Hours panel
// counts.
#include "FakePanels.h"
#include "LivePanels.h"
#include "RealPanels.h"
#include "ui/data/HoursModel.h"
#include "ui/style/Icons.h"

#include <QDateTime>
#include <QLabel>
#include <QTest>
#include <QTimeZone>

using namespace highraven;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

// The hour that begins at `start`, and the sessions that it lists, with the minutes that it counts:
// "hour 50", "s1 40".
QStringList hourOf(const HoursModel &model, Time start)
{
    QStringList lines;
    bool isIn = false;
    for (const HourRow &row : model.rows()) {
        if (row.isHeading) {
            isIn = row.start == start;
            if (isIn)
                lines << u"hour %1"_s.arg(row.countedSeconds / 60);
        } else if (isIn) {
            lines << u"%1 %2"_s.arg(row.sessionId.section(u':', 1)).arg(row.countedSeconds / 60);
        }
    }
    return lines;
}

} // namespace

class PanelsTest : public QObject
{
    Q_OBJECT

private slots:
    void registry()
    {
        PanelRegistry registry;
        addFakePanels(registry);
        QCOMPARE(registry.types().size(), std::size_t(2));
        QCOMPARE(registry.types()[0]->id(), QStringLiteral("alpha"));
        QVERIFY(registry.contains("beta"));
        QVERIFY(!registry.contains("gamma"));
        QCOMPARE(registry.type("beta").name(), QStringLiteral("Beta"));

        // A second one with the same ID takes the place of the first.
        registry.add(std::make_unique<FakePanelType>(QStringLiteral("alpha")));
        QCOMPARE(registry.types().size(), std::size_t(2));
        QCOMPARE(registry.types()[0]->id(), QStringLiteral("alpha"));
    }

    void unknownKeepsItsSettings()
    {
        const PanelRegistry registry;
        const PanelType &type = registry.type("gamma");
        QCOMPARE(&type, &registry.type("gamma"));
        QCOMPARE(type.id(), QStringLiteral("gamma"));
        QVERIFY(registry.types().empty()); // not offered

        const std::unique_ptr<PanelWidget> widget(type.createWidget(nullptr));
        const QJsonObject settings{{"anything", QJsonObject{{"at", "all"}}}};
        widget->setSettings(settings);
        QCOMPARE(widget->settings(), settings);
        auto *text = widget->findChild<QLabel *>("messageText");
        QVERIFY(text);
        QVERIFY(text->text().contains("gamma"));
    }

    // The IDs are in the saved dashboards, so they never change.
    void realPanels()
    {
        const testing::RealPanels panels;
        QStringList ids;
        for (const PanelType *type : panels.registry.types()) {
            ids << type->id();
            QVERIFY(!type->name().isEmpty());
            QVERIFY(!type->icon().isNull());
        }
        QCOMPARE(ids, (QStringList{"sessions", "activity", "notifications", "hours"}));
    }

    // Each setting of the card Time, and two Hours panels side by side that count the same day
    // each as it says (docs/milestones.md, M19).
    void hoursCountAsTheySay()
    {
        QApplication::setStyle(new AppStyle);
        testing::LivePanels live;
        // In an hour of its own, which is over, so that nothing goes on in it.
        const Time hour = Time(std::chrono::floor<std::chrono::hours>(live.now())) - 2h;
        // The collector's days are those of UTC here.
        const QDate day =
            QDateTime::fromMSecsSinceEpoch(hour.time_since_epoch().count(), QTimeZone::UTC).date();
        testing::Script asks(u"asks"_s);
        testing::Script leads(u"leads"_s);
        testing::Script summed(u"summed"_s);
        live.board().apply(
            {asks.turn(hour), asks.tool(hour + 10min), asks.question(hour + 20min, u"Which?"_s),
             leads.turn(hour), leads.subagent(EventType::SubagentStart, hour + 5min, u"x1"_s),
             leads.turnEnd(hour + 10min), leads.tool(hour + 25min, u"x1"_s),
             leads.tool(hour + 40min, u"x1"_s),
             leads.subagent(EventType::SubagentEnd, hour + 50min, u"x1"_s), summed.turn(hour),
             summed.turnEnd(hour + 30s), summed.summary(hour + 2min, u"Renamed a file"_s)});
        QVERIFY(live.connect());

        // As before M19, and with waiting counted and the background left out.
        HoursCount before;
        before.list = HoursCount::List::SummaryOrWorked;
        before.least = 0s;
        HoursCount waits;
        waits.waiting = true;
        waits.background = false;
        const auto make = [&live](const HoursCount &count) {
            auto panel = live.make(u"hours"_s, {{"count", count.toJson()}});
            panel->resize(600, 400);
            panel->show();
            return panel;
        };
        const auto modelOf = [](const PanelWidget &panel) {
            return qobject_cast<HoursModel *>(
                panel.findChild<RowListView *>(u"hoursList"_s)->model());
        };
        const auto first = make(before);
        const auto second = make(waits);
        HoursModel *today = modelOf(*first);
        HoursModel *counted = modelOf(*second);
        today->setDay(day);
        counted->setDay(day);
        QTRY_VERIFY(today->isLoaded() && counted->isLoaded());
        QCOMPARE(hourOf(*today, hour),
                 (QStringList{u"hour 70"_s, u"summed 0"_s, u"leads 50"_s, u"asks 20"_s}));
        // 20 min of work and the 30 min that a wait counts at most; the subagent's alone is idle.
        QCOMPARE(hourOf(*counted, hour), (QStringList{u"hour 60"_s, u"asks 50"_s, u"leads 10"_s}));
        const auto total = [](const PanelWidget &panel) {
            return panel.findChild<QLabel *>(u"dayWorked"_s);
        };
        QVERIFY(total(*first)->text().endsWith(" worked"_L1));
        QCOMPARE(total(*first)->toolTip(), u"Working, of all sessions together"_s);
        QVERIFY(total(*second)->text().endsWith(" worked or waiting"_L1));
        QVERIFY(total(*second)->toolTip().startsWith("Working and waiting for my answer"_L1));

        // Each setting alone, from the default.
        const auto set = [&first](const HoursCount &count) {
            first->setSettings({{"count", count.toJson()}});
        };
        HoursCount count;
        set(count);
        QTRY_COMPARE(hourOf(*today, hour),
                     (QStringList{u"hour 70"_s, u"leads 50"_s, u"asks 20"_s}));
        count.background = false;
        set(count);
        QTRY_COMPARE(hourOf(*today, hour),
                     (QStringList{u"hour 30"_s, u"asks 20"_s, u"leads 10"_s}));
        count = {};
        count.waiting = true;
        set(count);
        QTRY_COMPARE(hourOf(*today, hour),
                     (QStringList{u"hour 100"_s, u"leads 50"_s, u"asks 50"_s}));
        count.longestWait = 10min;
        set(count);
        QTRY_COMPARE(hourOf(*today, hour),
                     (QStringList{u"hour 80"_s, u"leads 50"_s, u"asks 30"_s}));
        count = {};
        count.least = 30min;
        set(count);
        QTRY_COMPARE(hourOf(*today, hour), (QStringList{u"hour 50"_s, u"leads 50"_s}));
        count = {};
        count.list = HoursCount::List::SummaryOrWorked;
        set(count);
        QTRY_COMPARE(hourOf(*today, hour),
                     (QStringList{u"hour 70"_s, u"summed 0"_s, u"leads 50"_s, u"asks 20"_s}));
    }

    // Sharp on a screen with a scale, and with nothing around the shape.
    void icons()
    {
        const QIcon icon = icons::icon(icons::Icon::Plus);
        const QPixmap pixmap = icon.pixmap(QSize(16, 16), 2.0);
        QCOMPARE(pixmap.size(), QSize(32, 32));
        const QImage image = pixmap.toImage();
        QCOMPARE(image.pixelColor(1, 1).alpha(), 0);
        QVERIFY(image.pixelColor(16, 16).alpha() > 0);

        QVERIFY(icons::isColourDot(icons::colourDot(Qt::red)));
        QVERIFY(!icons::isColourDot(icon));
        QVERIFY(icons::colourDot({}).isNull());
    }
};

QTEST_MAIN(PanelsTest)
#include "tst_panels.moc"
