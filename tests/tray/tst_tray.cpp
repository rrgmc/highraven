#include "support/VirtualTime.h"
#include "support/Wait.h"
#include "tray/Tray.h"

#include "FakeTrayPlace.h"
#include "tray/TrayPicture.h"

#include <QJsonArray>
#include <QSignalSpy>

#include <algorithm>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;
using Health = TrayView::Health;

namespace
{

QStringList texts(const QMenu &menu)
{
    QStringList texts;
    const QList<QAction *> actions = menu.actions();
    for (const QAction *action : actions) {
        if (!action->isSeparator())
            texts << action->text();
    }
    return texts;
}

QAction *entry(const QMenu &menu, const QString &text)
{
    const QList<QAction *> actions = menu.actions();
    for (QAction *action : actions) {
        if (action->text() == text)
            return action;
    }
    qFatal("no entry %s", qPrintable(text));
    return nullptr;
}

QJsonObject watcher(const QJsonObject &collector)
{
    return {{"collectors"_L1, QJsonArray{collector}}};
}

} // namespace

class TrayTest : public QObject
{
    Q_OBJECT

public:
    static void initMain() { VirtualTime::installForGui(); }

private slots:
    void init();
    void showsTheState();
    void showsTheVersion();
    void waitsForTheTaskbar();
    void goesOnWithoutATray();
    void opensTheUi();
    void commandThatComesAndGoes();
    void switches();
    void watcherViews_data();
    void watcherViews();
    void collectorViews();
    void toolTipIsShort();
    void picturesDiffer();

private:
    Tray::Program program();

    FakeTrayPlace m_place;
    TrayView m_view;
    std::optional<bool> m_on;
    QString m_problem;
    int m_opened = 0;
    int m_stopped = 0;
    VirtualTime &m_time = VirtualTime::get();
};

void TrayTest::init()
{
    m_place.isThere = true;
    m_place.looks = 0;
    m_view = {.health = Health::Good, .lines = {u"home: connected"_s}};
    m_on = false;
    m_problem.clear();
    m_opened = m_stopped = 0;
}

Tray::Program TrayTest::program()
{
    Tray::Switch entry;
    entry.text = u"Switch"_s;
    entry.state = [this] { return m_on; };
    entry.set = [this](bool on) {
        if (m_problem.isEmpty())
            m_on = on;
        return m_problem;
    };
    Tray::Program program;
    program.app = App::Watcher;
    program.name = u"Example"_s;
    program.look = [this] { return m_view; };
    program.openUi = [this] { ++m_opened; };
    program.switches = {entry};
    program.stopText = u"Stop"_s;
    program.stop = [this] { ++m_stopped; };
    return program;
}

void TrayTest::showsTheState()
{
    const Tray::Timing timing;
    Tray tray(program(), m_place.place(), timing);
    QVERIFY(tray.isShown());
    QCOMPARE(m_place.icon->toolTip, u"Example\nhome: connected"_s);
    QCOMPARE(texts(tray.menu()), (QStringList{u"Example"_s, u"home: connected"_s,
                                              u"&Open High Raven"_s, u"Switch"_s, u"Stop"_s}));
    m_view = {.health = Health::Waiting, .lines = {u"R & D: not reached"_s}};
    m_time.advance(timing.look - 1ms);
    QCOMPARE(m_place.icon->toolTip, u"Example\nhome: connected"_s);
    m_time.advance(1ms);
    QCOMPARE(m_place.icon->toolTip, u"Example\nR & D: not reached"_s);
    QCOMPARE(texts(tray.menu())[1], u"R && D: not reached"_s);
    const int pictures = m_place.icon->pictures;
    m_view.lines << u"more"_s;
    m_time.advance(timing.look);
    QVERIFY(m_place.icon->toolTip.endsWith("more"_L1));
    QCOMPARE(m_place.icon->pictures, pictures); // only with what the picture shows
    m_view.withCollector = true;
    m_time.advance(timing.look);
    QCOMPARE(m_place.icon->pictures, pictures + 1);
}

void TrayTest::showsTheVersion()
{
    Tray::Program versioned = program();
    versioned.version = u"1.2.3"_s;
    Tray tray(versioned, m_place.place(), Tray::Timing());
    QCOMPARE(texts(tray.menu()).first(), u"Example 1.2.3"_s);
    QCOMPARE(m_place.icon->toolTip, u"Example\nhome: connected"_s);
}

void TrayTest::waitsForTheTaskbar()
{
    m_place.isThere = false;
    const Tray::Timing timing;
    Tray tray(program(), m_place.place(), timing);
    QSignalSpy shown(&tray, &Tray::shown);
    QCOMPARE(m_place.looks, 1);
    m_time.advance(timing.retry * 3);
    QCOMPARE(m_place.looks, 4);
    QVERIFY(!tray.isShown());
    m_place.isThere = true;
    m_time.advance(timing.retry - 1ms);
    QCOMPARE(shown.size(), 0);
    m_time.advance(1ms);
    QCOMPARE(shown.size(), 1);
    QVERIFY(m_place.icon);
    QCOMPARE(m_place.icon->toolTip, u"Example\nhome: connected"_s);
}

void TrayTest::goesOnWithoutATray()
{
    m_place.isThere = false;
    Tray::Timing timing;
    timing.retry = 2s;
    timing.giveUp = 6s;
    Tray tray(program(), m_place.place(), timing);
    QSignalSpy gaveUp(&tray, &Tray::gaveUp);
    m_time.advance(timing.giveUp - 1ms);
    QCOMPARE(gaveUp.size(), 0);
    m_time.advance(1ms);
    QCOMPARE(gaveUp.size(), 1);
    QCOMPARE(m_place.looks, 4); // at once, and three times again
    QVERIFY(!tray.isShown());
    m_time.advance(timing.retry * 3);
    QCOMPARE(m_place.looks, 4);
}

void TrayTest::opensTheUi()
{
    Tray tray(program(), m_place.place(), Tray::Timing());
    emit m_place.icon->triggered();
    QCOMPARE(m_opened, 1);
    entry(tray.menu(), u"&Open High Raven"_s)->trigger();
    QCOMPARE(m_opened, 2);
    entry(tray.menu(), u"Stop"_s)->trigger();
    QCOMPARE(m_stopped, 1);
}

void TrayTest::commandThatComesAndGoes()
{
    Tray::Program program = this->program();
    QString text;
    int runs = 0;
    program.commands = {
        {.text = {}, .run = [&runs] { ++runs; }, .changingText = [&text] { return text; }}};
    Tray tray(std::move(program), m_place.place(), Tray::Timing());
    const auto isThere = [&tray](const QString &name) {
        const QList<QAction *> actions = tray.menu().actions();
        return std::ranges::any_of(actions, [&name](const QAction *action) {
            return action->isVisible() && !action->isSeparator() && action->text() == name;
        });
    };
    QVERIFY(!isThere({}));
    text = u"Use it"_s;
    emit tray.menu().aboutToShow();
    QVERIFY(isThere(text));
    entry(tray.menu(), text)->trigger();
    QCOMPARE(runs, 1);
    text.clear();
    emit tray.menu().aboutToShow();
    QVERIFY(!isThere(u"Use it"_s));
}

void TrayTest::switches()
{
    Tray tray(program(), m_place.place(), Tray::Timing());
    QAction *action = entry(tray.menu(), u"Switch"_s);
    QVERIFY(action->isEnabled());
    QVERIFY(!action->isChecked());
    action->trigger();
    QVERIFY(m_on == true);
    QVERIFY(action->isChecked());

    // Something else changed it, so the menu looks each time it opens.
    m_on = false;
    emit tray.menu().aboutToShow();
    QVERIFY(!action->isChecked());

    m_problem = u"it did not work"_s;
    action->trigger();
    QVERIFY(!action->isChecked());
    QVERIFY(texts(tray.menu()).contains(m_problem));
    m_problem.clear();
    action->trigger();
    QVERIFY(action->isChecked());
    QVERIFY(!texts(tray.menu()).contains("it did not work"_L1));

    m_on.reset();
    emit tray.menu().aboutToShow();
    QVERIFY(!action->isEnabled());
}

void TrayTest::watcherViews_data()
{
    QTest::addColumn<QJsonObject>("status");
    QTest::addColumn<Health>("health");
    QTest::addColumn<QString>("line");
    const QJsonObject good{{"name"_L1, "home"_L1}, {"reached"_L1, true}};
    QTest::newRow("good") << watcher(good) << Health::Good << u"home: connected"_s;
    QJsonObject offered = watcher({{"name"_L1, "home"_L1}, {"last_error"_L1, "gone"_L1}});
    offered.insert("offered"_L1, "laptop"_L1);
    QTest::newRow("another one") << offered << Health::Waiting
                                 << u"laptop could be used meanwhile"_s;
    QTest::newRow("none") << QJsonObject() << Health::Waiting << u"No collector is paired"_s;
    QTest::newRow("starting") << watcher({{"name"_L1, "home"_L1}}) << Health::Starting
                              << u"home: connecting..."_s;
    QTest::newRow("away") << watcher({{"name"_L1, "home"_L1},
                                      {"last_error"_L1, "refused"_L1},
                                      {"queued"_L1, 12}})
                          << Health::Waiting << u"home: not reached, 12 events wait"_s;
    QTest::newRow("lost") << watcher(
                                 {{"name"_L1, "home"_L1}, {"reached"_L1, true}, {"dropped"_L1, 3}})
                          << Health::Trouble << u"home: 3 events were too many, and are lost"_s;
    QJsonObject paused = watcher(good);
    paused.insert("paused"_L1, true);
    QTest::newRow("paused") << paused << Health::Waiting << u"Tracking is paused"_s;
    const QJsonObject list{{"agent"_L1, "Claude Code"_L1}, {"what"_L1, "the task list"_L1}};
    const QJsonObject use{{"agent"_L1, "Codex"_L1}, {"what"_L1, "the use of tokens"_L1}};
    QJsonObject changed = watcher(good);
    changed.insert("unreadable"_L1, QJsonArray{list});
    QTest::newRow("a changed format")
        << changed << Health::Good << u"Cannot read the task list of Claude Code"_s;
    changed.insert("unreadable"_L1, QJsonArray{list, use});
    QTest::newRow("two of them") << changed << Health::Good
                                 << u"Cannot read the task list of Claude Code, and 1 more"_s;
}

void TrayTest::watcherViews()
{
    QFETCH(const QJsonObject, status);
    QFETCH(const Health, health);
    QFETCH(const QString, line);
    const TrayView view = watcherView(status);
    QCOMPARE(view.health, health);
    QCOMPARE(view.lines.last(), line);
}

void TrayTest::collectorViews()
{
    QJsonObject status{{"place"_L1, "port 1 of every address"_L1},
                       {"sessions"_L1, 3},
                       {"depend_on_you"_L1, 1},
                       {"machines"_L1, 2}};
    const TrayView view = collectorView(status);
    QCOMPARE(view.health, Health::Good);
    QCOMPARE(view.lines, (QStringList{u"Listening at port 1 of every address"_s,
                                      u"3 sessions, 1 depends on you"_s, u"2 paired machines"_s}));
    status["depend_on_you"_L1] = 2;
    QCOMPARE(collectorView(status).lines.at(1), u"3 sessions, 2 depend on you"_s);
    status["depend_on_you"_L1] = 0;
    QCOMPARE(collectorView(status).lines.at(1), u"3 sessions"_s);
    status["pairing"_L1] = true;
    status["machines"_L1] = 0;
    QCOMPARE(collectorView(status).lines.mid(2),
             (QStringList{u"No machine is paired"_s, u"Open for pairing"_s}));
    status["ntfy_error"_L1] = u"x"_s;
    QCOMPARE(collectorView(status).health, Health::Waiting);
    status["last_error"_L1] = u"disk full"_s;
    QCOMPARE(collectorView(status).health, Health::Trouble);
    QCOMPARE(collectorView(status).lines.last(), u"disk full"_s);
}

void TrayTest::toolTipIsShort()
{
    const TrayView view{.health = Health::Good, .lines = {QString(200, u'x')}};
    const QString text = trayToolTip(u"Example"_s, view);
    QCOMPARE(text.size(), 127);
    QVERIFY(text.endsWith("x..."_L1));
    // Never half of a character.
    const TrayView birds{.health = Health::Good, .lines = {u"\U0001F426"_s.repeated(100)}};
    QVERIFY(trayToolTip(u"Example"_s, birds).isValidUtf16());
    QVERIFY(trayToolTip(u"Examples"_s, birds).isValidUtf16());
}

// Also where the system gives them one color.
void TrayTest::picturesDiffer()
{
    for (const bool oneColour : {false, true}) {
        QList<QImage> seen;
        for (const App app : {App::Watcher, App::Collector}) {
            for (const Health health :
                 {Health::Good, Health::Starting, Health::Waiting, Health::Trouble}) {
                const QIcon icon = trayPicture(app, health, oneColour);
                QCOMPARE(icon.isMask(), oneColour);
                const QImage image = icon.pixmap(16, 16).toImage();
                QVERIFY(!seen.contains(image));
                seen << image;
            }
        }
    }
}

QTEST_MAIN(TrayTest)
#include "tst_tray.moc"
