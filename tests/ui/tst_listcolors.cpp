// The backgrounds of the rows of the session list, and the dots of what is at work.
#include "InMemorySessionPanelFixture.h"
#include "mirante/look/Colors.h"
#include "support/VirtualTime.h"
#include "ui/SettingsDialog.h"
#include "ui/rows/BusyMotion.h"
#include "ui/rows/PartsWidget.h"
#include "ui/rows/RowDelegate.h"
#include "ui/sessions/SessionDetails.h"

#include <QCheckBox>
#include <QComboBox>
#include <QJsonArray>
#include <QPushButton>
#include <QScopeGuard>
#include <QScreen>

#include <algorithm>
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
        // The stripes and what needs me have a fill too.
        useRows(live->data(), {.highlight = Highlight::Stays, .stripes = false, .edges = false});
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
        useRows(live->data(), {.highlight = Highlight::Off, .stripes = false, .edges = false});
        QVERIFY(!drawn("Second").fill.isValid());
        useRows(live->data(), {.highlight = Highlight::Stays, .stripes = false, .edges = false});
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
        useRows(live->data(), {.stripes = false, .edges = false});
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
        useRows(live->data(), {.highlight = Highlight::Off, .stripes = false, .edges = false});
        for (const char *title : {"First", "Second", "Third"})
            QVERIFY(!drawn(title).fill.isValid());
        useRows(live->data(), {.highlight = Highlight::Off, .edges = false});
        QVERIFY(!drawn("First").fill.isValid());
        QVERIFY(drawn("Second").fill.isValid());
        QVERIFY(!drawn("Third").fill.isValid());
        // Each group starts again.
        panel->setSettings({{"order", "title"}});
        QVERIFY(drawn("Second").fill.isValid());
        QVERIFY(!drawn("Third").fill.isValid());
    }

    // What needs me is found at a glance: in the row, and in the heading of its group.
    void whatNeedsMe()
    {
        start({{"order", "title"}});
        useRows(live->data(), {.highlight = Highlight::Stays});
        const auto badgeIn = [this](const QString &title, const QString &text) {
            const RowDrawing drawing = drawn(title);
            const auto found = std::ranges::find(drawing.parts, text, &RowPart::text);
            return found == drawing.parts.end() ? RowPart() : *found;
        };
        const QColor amber =
            mirante::colors::mix(list()->palette().color(QPalette::Base), rowcolors::attention,
                                 rowcolors::attentionShade(false));
        // It is the last active one of its group too, whose highlight is not to hide this.
        QCOMPARE(drawn("First").fill, amber);
        QVERIFY(drawn("Second").fill != amber);
        const RowPart status = badgeIn("First", "Needs you");
        QVERIFY(status.isSolid);
        QCOMPARE(status.color, rowcolors::urgent);
        const RowPart count = badgeIn("shop", "1 needs input");
        QVERIFY(count.isSolid);
        QCOMPARE(count.color, rowcolors::urgent);

        // The settings can leave out the colors of the row. The badges say it still.
        useRows(live->data(), {.highlight = Highlight::Off, .stripes = false, .edges = false});
        QVERIFY(!drawn("First").fill.isValid());
        QVERIFY(badgeIn("First", "Needs you").isSolid);
        useRows(live->data(), {.highlight = Highlight::Off, .stripes = false});
        QCOMPARE(drawn("First").fill, amber);

        // A guess does not stand out as much, nor does a group that has only guesses.
        Session guess = session(*one);
        guess.stateConfidence = Confidence::Inferred;
        live->data().put(guess);
        QCoreApplication::processEvents();
        QVERIFY(!drawn("First").fill.isValid());
        QCOMPARE(drawn("First").edge, rowcolors::guess);
        QVERIFY(badgeIn("First", "May need you").isGuess);
        QVERIFY(!badgeIn("First", "May need you").isSolid);
        QCOMPARE(badgeIn("shop", "1 needs input").color, rowcolors::attention);
        QVERIFY(!badgeIn("shop", "1 needs input").isSolid);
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
            SettingsDialog dialog({}, {.data = &live->data()},
                                  [](const UiSettings &, bool) { return QString(); });
            auto *highlight = dialog.findChild<QComboBox *>("highlight");
            QCOMPARE(highlight->currentText(), "For 15 seconds");
            highlight->setCurrentIndex(highlight->findText("Always"));
            auto *spacing = dialog.findChild<QComboBox *>("spacing");
            QCOMPARE(spacing->currentText(), "Small");
            spacing->setCurrentIndex(spacing->findText("Large"));
            auto *stripes = dialog.findChild<QCheckBox *>("stripes");
            QVERIFY(stripes->isChecked());
            stripes->click();
            auto *edges = dialog.findChild<QCheckBox *>("edges");
            QVERIFY(edges->isChecked());
            edges->click();
            if (isOk)
                dialog.okButton()->click();
        };
        change(false);
        QCOMPARE(layouts.set().rows(), RowsLook());
        const SessionLayoutSet before = layouts.set();
        change(true);
        QCOMPARE(layouts.set().rows(), (RowsLook{.highlight = Highlight::Stays,
                                                 .spacing = RowsLook::Spacing::Wide,
                                                 .stripes = false,
                                                 .edges = false}));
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
        useRows(live->data(), {.highlight = Highlight::Off, .edges = false});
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
        QVERIFY(shadeOf("shop") >= 3 * shadeOf("Second"));
    }

    void colorsOfTheGroups()
    {
        start();
        QVERIFY(!drawn("shop").fill.isValid());
        panel->setSettings({{"group_colouring", "one"}, {"group_colour", "#ff0000"}});
        QCOMPARE(drawn("shop").edge, QColor("#ff0000"));
        QCOMPARE(drawn("site").edge, QColor("#ff0000"));
        // Only the sessions go without theirs.
        useRows(live->data(), {.edges = false});
        QCOMPARE(drawn("shop").edge, QColor("#ff0000"));

        panel->setSettings({{"group_colouring", "each"}});
        const QColor shop = drawn("shop").edge;
        QVERIFY(shop.isValid() && drawn("site").edge.isValid());
        QVERIFY(shop != drawn("site").edge);

        // The one from its menu goes before, in every list, and also where the list has none.
        const auto choose = [&](const QString &name) {
            QMenu menu;
            sessions()->fillMenu(&menu, indexOf(list(), "shop"));
            QAction *action = actionOf(*menu.findChild<QMenu *>("groupColorMenu"), name);
            QVERIFY(action);
            action->trigger();
        };
        choose("Pink");
        QCOMPARE(drawn("shop").edge, QColor("#ec4899"));
        panel->setSettings({});
        QCOMPARE(drawn("shop").edge, QColor("#ec4899"));
        QVERIFY(!drawn("site").edge.isValid());
        choose("As the List Has It");
        QVERIFY(!drawn("shop").edge.isValid());
        panel->setSettings({{"group_colouring", "each"}});
        QCOMPARE(drawn("shop").edge, shop); // as before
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
        QVERIFY(!iconOf("shop"));
        panel->setSettings({{"group_icons", true}});
        QCOMPARE(iconOf("shop").value().icon, icons::Icon::Project);
        QVERIFY(iconOf("shop")->chosenIcon.isEmpty());

        // The one that was chosen for the pill, and its short text.
        live->board().setLook(
            {"project", "example/shop", {"lucide:store", PillLook::Shows::Text, "S"}});
        QTRY_VERIFY(iconOf("S"));
        QCOMPARE(iconOf("S")->chosenIcon, "lucide:store");
        const RowDrawing heading = drawn("S");
        QVERIFY(std::ranges::any_of(heading.parts, [](const RowPart &part) {
            return part.text == "S" && part.toolTip == "example/shop";
        }));
        QVERIFY(iconOf("site")->chosenIcon.isEmpty());

        panel->setSettings({{"group_icons", true}, {"group", QJsonArray{"agent"}}});
        QCOMPARE(iconOf(titles().first()).value().icon, icons::Icon::AgentClaude);
        // A state has no pill, and so no icon.
        panel->setSettings({{"group_icons", true}, {"group", QJsonArray{"status"}}});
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
        m_time.advance(8s);
        QVERIFY(paintings >= 10); // nothing else changes
        const auto reach = [&](auto predicate) {
            for (int step = 0; step < 90 && !predicate(); ++step)
                m_time.advance(100ms);
            return predicate();
        };
        QVERIFY(reach([] { return busymotion::strength() < 0.5; }));
        QVERIFY(reach([] { return busymotion::strength() > 0.9; }));
        QVERIFY(reach([] { return busymotion::sweep() && *busymotion::sweep() < 0.3; }));
        QVERIFY(reach([] { return busymotion::sweep() > 0.7; }));
        // Then they rest for some seconds, in their full color, and nothing is painted.
        QVERIFY(reach([] { return !busymotion::sweep() && busymotion::strength() == 1; }));
        m_time.advance(200ms); // the picture of the rest
        paintings = 0;
        m_time.advance(4s);
        QCOMPARE(paintings, 0);
        QCOMPARE(busymotion::strength(), 1.0);
        m_time.advance(1500ms);
        QVERIFY(paintings > 0);
        busymotion::setOn(false);
        m_time.advance(8s); // what was under way
        paintings = 0;
        m_time.advance(8s);
        QCOMPARE(paintings, 0);
    }

    // A step paints only the dots and the bars, and they look as in a painting of the whole list.
    void aStepLooksLikeAPainting()
    {
        const auto again = qScopeGuard([] { busymotion::setOn(true); });
        busymotion::setOn(true);
        start();
        Session works = session(*two);
        works.tasks = {{"Build", Task::Status::InProgress, live->now()}, {"Test"}};
        works.tasksAt = live->now();
        live->data().put(works);
        m_time.advance(1ms);
        const auto shown = [this] {
            QWidget *window = list()->window();
            return window->screen()->grabWindow(window->winId()).toImage();
        };
        const auto advanceTo = [this](bool moves) {
            for (int step = 0; step < 90; ++step) {
                m_time.advance(100ms);
                if (moves ? busymotion::sweep() > 0.4 : busymotion::strength() == 1)
                    return true;
            }
            return false;
        };
        QVERIFY(advanceTo(false));
        m_time.advance(200ms);
        const QImage before = shown();
        QVERIFY(!before.isNull());
        int paintings = 0;
        PaintCounter counter(paintings);
        list()->viewport()->installEventFilter(&counter);
        QVERIFY(advanceTo(true));
        QVERIFY(paintings >= 5);
        // To the moment of a step: later, a painting shows another one.
        paintings = 0;
        const auto hasStepped = [&paintings] { return paintings > 0; };
        for (int wait = 0; wait < 300 && !hasStepped(); ++wait)
            m_time.advance(1ms);
        QVERIFY(hasStepped());
        const QImage after = shown();
        QVERIFY(after != before);
        list()->viewport()->repaint();
        QCOMPARE(shown(), after);
    }

    // It paints them from what it knows, as to arrange a row costs far more than its dot.
    void aStepArrangesNothing()
    {
        const auto again = qScopeGuard([] { busymotion::setOn(true); });
        busymotion::setOn(true);
        start();
        PartsWidget parts;
        int arranged = 0;
        QColor color(Qt::blue);
        parts.setArrange([&](int width, const RowStyle &style) {
            ++arranged;
            RowDrawing drawing;
            drawing.height = 20;
            RowLine line(drawing, style, 0, width, 0, 20);
            line.busy(color);
            line.text("Build", Look::Plain);
            return drawing;
        });
        parts.resize(200, 20);
        parts.show();
        QVERIFY(waitForWindowExposed(&parts));
        parts.repaint();
        int paintings = 0;
        PaintCounter counter(paintings);
        parts.installEventFilter(&counter);
        arranged = 0;
        m_time.advance(8s);
        QVERIFY(paintings >= 4);
        QCOMPARE(arranged, 0);
        // Anything else is painted anew, and the next steps know it.
        color = Qt::red;
        parts.update();
        m_time.advance(0ms);
        QVERIFY(arranged > 0);
        arranged = 0;
        m_time.advance(8s);
        QCOMPARE(arranged, 0);
        const auto dot = [&parts] { return parts.grab().toImage().pixelColor(4, 10); };
        QVERIFY(dot().red() > dot().blue());

        // Turned off, the dot stays in its full color, and nothing is painted.
        busymotion::setOn(false);
        m_time.advance(8s);
        paintings = 0;
        m_time.advance(8s);
        QCOMPARE(paintings, 0);
    }

    // A bar as large as its widget, as in the details of a session: its step is not taken for the
    // painting of what came after it.
    void aNewBarIsNoStep()
    {
        const auto again = qScopeGuard([] { busymotion::setOn(true); });
        busymotion::setOn(true);
        start();
        PartsWidget parts;
        const auto show = [&parts](const QColor &color) {
            parts.setArrange([color](int width, const RowStyle &) {
                RowDrawing drawing;
                drawing.height = 10;
                RowPart bar;
                bar.kind = RowPart::Kind::Meter;
                bar.share = 1;
                bar.isBusy = true;
                bar.color = color;
                bar.rect = QRect(0, 0, width, 10);
                drawing.parts.push_back(bar);
                return drawing;
            });
        };
        show(Qt::blue);
        parts.resize(200, 10);
        parts.show();
        QVERIFY(waitForWindowExposed(&parts));
        parts.repaint();
        // The timer of the step ends while nothing can be painted.
        parts.hide();
        m_time.advance(8s);
        show(Qt::red);
        const QColor shown = parts.grab().toImage().pixelColor(100, 5);
        QVERIFY2(shown.red() > shown.blue(), qPrintable(shown.name()));
    }

    // The details of a session move as the lists do: once, and then they rest.
    void theDetailsRestToo()
    {
        const auto again = qScopeGuard([] { busymotion::setOn(true); });
        busymotion::setOn(true);
        start();
        Session works = session(*two);
        works.tasks = {{"Build", Task::Status::InProgress, live->now()}, {"Test"}};
        works.tasksAt = live->now();
        works.progress = Progress{.percent = 40};
        works.progressAt = live->now();
        PullStatus pull;
        pull.number = 7;
        pull.url = "https://github.com/example/shop/pull/7";
        pull.state = "open";
        pull.polledAt = live->now();
        pull.checks.emplace().running = 1;
        works.forge = {{".", "github.com/example/shop", {}, {pull}, {}, {}}};
        live->data().put(works);
        SessionDetails details(live->data(), two->key(), {});
        details.resize(900, 900);
        details.show();
        QVERIFY(waitForWindowExposed(&details));
        for (const char *name : {"sessionTags", "progressBar", "tasks", "repositories"}) {
            auto *parts = details.findChild<PartsWidget *>(name);
            QVERIFY2(parts && parts->isVisible(), name);
            int paintings = 0;
            PaintCounter counter(paintings);
            parts->installEventFilter(&counter);
            const auto paintedIn = [&](std::chrono::milliseconds time) {
                paintings = 0;
                m_time.advance(time);
                return paintings;
            };
            for (int step = 0; step < 90 && busymotion::strength() != 1; ++step)
                m_time.advance(100ms);
            m_time.advance(200ms);
            QVERIFY2(paintedIn(2s) <= 1, name); // at most what the clock of the window redraws
            QVERIFY2(paintedIn(7400ms) >= 10, name);
            busymotion::setOn(false);
            m_time.advance(8s);
            QVERIFY2(paintedIn(3s) <= 1, name);
            busymotion::setOn(true); // it starts again by itself
            m_time.advance(0ms);
        }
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
