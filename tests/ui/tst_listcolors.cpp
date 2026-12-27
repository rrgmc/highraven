// The backgrounds of the rows of the session list, and the dots of what is at work.
#include "InMemorySessionPanelFixture.h"
#include "support/VirtualTime.h"
#include "ui/SettingsDialog.h"
#include "ui/rows/BusyMotion.h"
#include "ui/rows/RowDelegate.h"
#include "ui/sessions/SessionDetails.h"

#include <QCheckBox>
#include <QComboBox>
#include <QJsonArray>
#include <QPushButton>
#include <QScopeGuard>

#include <cstdlib>
#include <functional>
#include <optional>
#include <utility>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;

using Highlight = RowsLook::Highlight;

class ListColorsTest : public InMemorySessionPanelFixture
{
    Q_OBJECT

public:
    static void initMain() { VirtualTime::installForGui(); }

private slots:
    void theLastActiveOfEachGroup()
    {
        // "First" asked 5 minutes ago, after all that "Second" did.
        start({{"order", "title"}});
        useRows(live->data(),
                {.highlight = Highlight::Stays, .stripes = false}); // they have a fill too
        QVERIFY(drawn("First").fill.isValid());
        QVERIFY(!drawn("Second").fill.isValid());
        QVERIFY(!drawn("Third").fill.isValid()); // alone in its group

        live->board().apply({two->tool(live->now())});
        QVERIFY(drawn("Second").fill.isValid());
        QVERIFY(!drawn("First").fill.isValid());

        // With no groups there is one of all.
        panel->setSettings({{"order", "title"}, {"group", QJsonArray()}});
        QVERIFY(drawn("Second").fill.isValid());
        QVERIFY(!drawn("First").fill.isValid() && !drawn("Third").fill.isValid());

        panel->setSettings({{"order", "title"}});
        useRows(live->data(), {.highlight = Highlight::Off, .stripes = false});
        QVERIFY(!drawn("Second").fill.isValid());
        useRows(live->data(), {.highlight = Highlight::Stays, .stripes = false});
        QVERIFY(drawn("Second").fill.isValid());
        // Where it is the first one anyway.
        panel->setSettings({{"order", toText(SessionOrder::LastActivity)}});
        QVERIFY(!drawn("Second").fill.isValid());
    }

    // The highlight stays for 15 seconds after the last event and then fades over 2 seconds.
    void theHighlightFades()
    {
        const auto again = qScopeGuard([] { busymotion::setOn(true); });
        busymotion::setOn(true);
        start({{"order", "title"}});
        useRows(live->data(), {.stripes = false});
        QVERIFY(!drawn("First").fill.isValid()); // the last active one, 5 minutes ago

        // What the last painting of the list by itself showed.
        bool wasShown = false;
        OnPaint onPaint([&] { wasShown = drawn("Second").fill.isValid(); });
        list()->viewport()->installEventFilter(&onPaint);
        live->board().apply({two->turnEnd(currentTime())});
        QCOMPARE(session(*two).state, SessionState::Finished); // so no dot has it painted
        m_time.advance(0ms);
        QVERIFY(wasShown);
        const QColor full = drawn("Second").fill;
        QVERIFY(full.isValid());

        m_time.advance(14s);
        QCOMPARE(drawn("Second").fill, full);
        QVERIFY(wasShown);

        // Mid-fade (between 15s and 17s): still shown, already fading toward the base.
        m_time.advance(1500ms);
        QVERIFY(drawn("Second").fill.isValid());
        QVERIFY(drawn("Second").fill != full);
        QVERIFY(wasShown);

        // Past 15s + 2s fade: the highlight is gone and the list painted itself without it.
        m_time.advance(1500ms);
        QVERIFY(!drawn("Second").fill.isValid());
        QVERIFY(!wasShown);

        live->board().apply({two->turn(currentTime())});
        QVERIFY(drawn("Second").fill.isValid());
        QVERIFY(!drawn("First").fill.isValid());
    }

    void stripes()
    {
        start({{"order", "title"}, {"group", QJsonArray()}});
        useRows(live->data(), {.highlight = Highlight::Off, .stripes = false});
        for (const char *title : {"First", "Second", "Third"})
            QVERIFY(!drawn(title).fill.isValid());
        useRows(live->data(), {.highlight = Highlight::Off});
        QVERIFY(!drawn("First").fill.isValid());
        QVERIFY(drawn("Second").fill.isValid());
        QVERIFY(!drawn("Third").fill.isValid());
        // Each group starts again.
        panel->setSettings({{"order", "title"}});
        QVERIFY(drawn("Second").fill.isValid());
        QVERIFY(!drawn("Third").fill.isValid());
    }

    // The settings of the app have the rows of every list, whatever its layout, and OK applies
    // them.
    void theSettings()
    {
        start({{"order", "title"}, {"group", QJsonArray()}, {"layout", "calm"}});
        SessionLayouts &layouts = live->data().layouts();
        const auto heightOf = [this] {
            return list()->visualRect(indexOf(list(), "Second")).height();
        };
        const int tight = heightOf();
        const auto change = [&](bool isOk) {
            SettingsDialog dialog(
                {}, std::nullopt, true, nullptr, nullptr, false,
                [](const UiSettings &, bool) { return QString(); }, nullptr);
            dialog.addSessionLists(layouts);
            auto *highlight = dialog.findChild<QComboBox *>("highlight");
            QCOMPARE(highlight->currentText(), "For 15 seconds");
            highlight->setCurrentIndex(highlight->findText("Always"));
            auto *spacing = dialog.findChild<QComboBox *>("spacing");
            QCOMPARE(spacing->currentText(), "Small");
            spacing->setCurrentIndex(spacing->findText("Large"));
            auto *stripes = dialog.findChild<QCheckBox *>("stripes");
            QVERIFY(stripes->isChecked());
            stripes->click();
            if (isOk)
                dialog.okButton()->click();
        };
        change(false);
        QCOMPARE(layouts.set().rows(), RowsLook());
        const SessionLayoutSet before = layouts.set();
        change(true);
        QCOMPARE(layouts.set().rows(), (RowsLook{.highlight = Highlight::Stays,
                                                 .spacing = RowsLook::Spacing::Wide,
                                                 .stripes = false}));
        QCOMPARE(layouts.set().layouts(), before.layouts());
        QVERIFY(drawn("First").fill.isValid());
        QVERIFY(!drawn("Second").fill.isValid());
        QTRY_VERIFY(heightOf() > tight);
    }

    // A shaded session is not to look like the heading of a group.
    void stripesAreFainterThanGroups_data()
    {
        QTest::addColumn<QColor>("base");
        QTest::addColumn<QColor>("text");
        QTest::newRow("light") << QColor(Qt::white) << QColor(Qt::black);
        QTest::newRow("dark") << QColor(0x1e, 0x1e, 0x1e) << QColor(Qt::white);
    }

    void stripesAreFainterThanGroups()
    {
        QFETCH(const QColor, base);
        QFETCH(const QColor, text);
        start({{"order", "title"}});
        useRows(live->data(), {.highlight = Highlight::Off});
        QPalette palette = list()->palette();
        palette.setColor(QPalette::Window, base);
        palette.setColor(QPalette::Base, base);
        palette.setColor(QPalette::Text, text);
        list()->setPalette(palette);
        list()->clearSelection();

        // How far the background of a row, at its right end, is from that of the list.
        const auto shadeOf = [&](const QString &title) {
            const QRect row = list()->visualRect(indexOf(list(), title));
            const QImage image = list()->viewport()->grab(row).toImage();
            const QColor shown = image.pixelColor(image.width() - 2, 2);
            return std::abs(shown.lightness() - base.lightness());
        };
        QCOMPARE(shadeOf("First"), 0);
        QVERIFY(shadeOf("Second") > 0);
        QVERIFY(shadeOf("example/shop") >= 3 * shadeOf("Second"));
    }

    void colorsOfTheGroups()
    {
        start();
        QVERIFY(!drawn("example/shop").fill.isValid());
        panel->setSettings({{"group_colouring", "one"}, {"group_colour", "#ff0000"}});
        QCOMPARE(drawn("example/shop").edge, QColor("#ff0000"));
        QCOMPARE(drawn("example/site").edge, QColor("#ff0000"));

        panel->setSettings({{"group_colouring", "each"}});
        const QColor shop = drawn("example/shop").edge;
        QVERIFY(shop.isValid() && drawn("example/site").edge.isValid());
        QVERIFY(shop != drawn("example/site").edge);

        // The one from its menu goes before, in every list, and also where the list has none.
        const auto choose = [&](const QString &name) {
            QMenu menu;
            sessions()->fillMenu(&menu, indexOf(list(), "example/shop"));
            QAction *action = actionOf(*menu.findChild<QMenu *>("groupColorMenu"), name);
            QVERIFY(action);
            action->trigger();
        };
        choose("Pink");
        QCOMPARE(drawn("example/shop").edge, QColor("#ec4899"));
        panel->setSettings({});
        QCOMPARE(drawn("example/shop").edge, QColor("#ec4899"));
        QVERIFY(!drawn("example/site").edge.isValid());
        choose("As the List Has It");
        QVERIFY(!drawn("example/shop").edge.isValid());
        panel->setSettings({{"group_colouring", "each"}});
        QCOMPARE(drawn("example/shop").edge, shop); // as before
    }

    // The heading of a group has the icon of its pill, once the list asks for it.
    void iconsOfTheGroups()
    {
        const auto iconOf = [this](const QString &title) {
            const RowDrawing row = drawn(title);
            const auto icon = std::ranges::find(row.parts, RowPart::Kind::Icon, &RowPart::kind);
            return icon == row.parts.end() ? std::nullopt : std::optional(*icon);
        };
        start();
        QVERIFY(!iconOf("example/shop"));
        panel->setSettings({{"group_icons", true}});
        QCOMPARE(iconOf("example/shop").value().icon, icons::Icon::Project);
        QVERIFY(iconOf("example/shop")->chosenIcon.isEmpty());

        // The one that was chosen for the pill, but never its short text.
        live->board().setLook(
            {"project", "example/shop", {"lucide:store", PillLook::Shows::Text, "S"}});
        QTRY_COMPARE(iconOf("example/shop")->chosenIcon, "lucide:store");
        QVERIFY(iconOf("example/site")->chosenIcon.isEmpty());

        panel->setSettings({{"group_icons", true}, {"group", QJsonArray{"agent"}}});
        QCOMPARE(iconOf(titles().first()).value().icon, icons::Icon::AgentClaude);
        // A state has no pill, and so no icon.
        panel->setSettings({{"group_icons", true}, {"group", QJsonArray{"state"}}});
        QVERIFY(!iconOf(titles().first()));
    }

    // A session has a fading dot, and a moving bar, only while it works.
    void fadingDots()
    {
        start();
        QVERIFY(hasFading(drawn("Second")));
        QVERIFY(!hasFading(drawn("First"))); // asks
        QVERIFY(!hasFading(drawn("Second"), "Build"));
        Session works = session(*two);
        works.tasks = {{"Build", Task::Status::InProgress, live->now()}};
        works.tasksAt = live->now();
        live->data().put(works);
        QVERIFY(hasFading(drawn("Second"), "Build"));
        const auto barMoves = [this] {
            const RowDrawing row = drawn("Second");
            return std::ranges::any_of(row.parts, [](const RowPart &part) {
                return part.kind == RowPart::Kind::Steps && part.isBusy;
            });
        };
        QVERIFY(barMoves());

        live->board().apply({two->turnEnd(live->now())});
        QVERIFY(!hasFading(drawn("Second")));
        QVERIFY(!barMoves());
    }

    // The timer runs only while such a dot is painted, and never for who wants less motion.
    void fadesOnlyWhereItShows()
    {
        const auto again = qScopeGuard([] { busymotion::setOn(true); });
        busymotion::setOn(false);
        QCOMPARE(busymotion::strength(), 1.0);
        QVERIFY(!busymotion::sweep());
        busymotion::setOn(true);
        start();
        int paintings = 0;
        PaintCounter counter(paintings);
        list()->viewport()->installEventFilter(&counter);
        paintings = 0;
        m_time.advance(300ms);
        QVERIFY(paintings >= 3); // nothing else changes
        const auto reach = [&](auto predicate) {
            for (int step = 0; step < 30 && !predicate(); ++step)
                m_time.advance(100ms);
            return predicate();
        };
        QVERIFY(reach([] { return busymotion::strength() < 0.5; }));
        QVERIFY(reach([] { return busymotion::strength() > 0.9; }));
        QVERIFY(reach([] { return busymotion::sweep() < 0.3; }));
        QVERIFY(reach([] { return busymotion::sweep() > 0.7; }));
        busymotion::setOn(false);
        m_time.advance(200ms); // what was under way
        paintings = 0;
        m_time.advance(400ms);
        QCOMPARE(paintings, 0);
    }

    // Two places far apart are painted without the rows between them.
    void paintsOnlyWhatFades()
    {
        start();
        QCOMPARE(list()->model()->rowCount(), 5);
        int painted = 0;
        qobject_cast<RowDelegate *>(list()->itemDelegate())
            ->setPainted([&painted](const RowDrawing &, const QPoint &) { ++painted; });
        const auto dotOf = [this](int row) {
            const QRect rect = list()->visualRect(list()->model()->index(row, 0));
            return QRect(rect.topLeft() + QPoint(4, 4), QSize(8, 8));
        };
        list()->viewport()->repaint();
        painted = 0;
        list()->viewport()->repaint(QRegion(dotOf(1)) + dotOf(4));
        QCOMPARE(painted, 2);
        painted = 0;
        list()->viewport()->repaint(QRegion(dotOf(1)) + dotOf(1).translated(20, 10));
        QCOMPARE(painted, 1); // once, also with two places in it
    }

private:
    class OnPaint : public QObject
    {
    public:
        explicit OnPaint(std::function<void()> then) : m_then(std::move(then)) {}
        bool eventFilter(QObject *, QEvent *event) override
        {
            if (event->type() == QEvent::Paint)
                m_then();
            return false;
        }

    private:
        std::function<void()> m_then;
    };

    class PaintCounter : public QObject
    {
    public:
        explicit PaintCounter(int &count) : m_count(count) {}
        bool eventFilter(QObject *, QEvent *event) override
        {
            m_count += event->type() == QEvent::Paint ? 1 : 0;
            return false;
        }

    private:
        int &m_count;
    };

    RowDrawing drawn(const QString &title) const
    {
        const auto *delegate = qobject_cast<RowDelegate *>(list()->itemDelegate());
        return delegate->arrange(indexOf(list(), title), 900, 900, delegate->styleOf(*list()));
    }
    // One whose tool tip has the text.
    static bool hasFading(const RowDrawing &drawing, const QString &text = {})
    {
        return std::ranges::any_of(drawing.parts, [&text](const RowPart &part) {
            return (part.kind == RowPart::Kind::Busy || part.isBusy) && part.toolTip.contains(text);
        });
    }

    VirtualTime &m_time = VirtualTime::get();
};

QTEST_MAIN(ListColorsTest)
#include "tst_listcolors.moc"

#include <algorithm>
#include <chrono>
