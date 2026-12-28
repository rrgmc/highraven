// The menu of the collector's app in the UI's menu bar.
#include "RealPanels.h"
#include "platform/channel/ProgramChannel.h"
#include "support/Wait.h"
#include "tray/MenuHost.h"
#include "ui/CollectorMenu.h"
#include "ui/MainWindow.h"

#include <QMenuBar>
#include <QTemporaryDir>

using namespace highraven;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

QStringList shownIn(const QMenu &menu)
{
    QStringList texts;
    const QList<QAction *> actions = menu.actions();
    for (const QAction *action : actions)
        texts << (action->isSeparator() ? u"-"_s : action->text());
    return texts;
}

const QStringList noApp{u"The collector's app is not running"_s};

} // namespace

class CollectorMenuTest : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        m_folder = std::make_unique<QTemporaryDir>();
        m_paths = std::make_unique<AppPaths>(m_folder->path());
        m_on = false;
        m_canPair = true;
        m_problem.clear();
        m_settingsPage.clear();
        m_connects = m_pairs = m_stops = 0;
        // The app is in this thread, so it cannot answer while the menu waits.
        m_menu = std::make_unique<CollectorMenu>(*m_paths, nullptr, 0ms);
    }

    void cleanup()
    {
        m_menu.reset();
        m_host.reset();
        m_channel.reset();
    }

    void hasTheAppsMenu()
    {
        startApp();
        open();
        const QStringList all{u"Collector 1.2.3"_s, u"A && B"_s,   u"-"_s,
                              u"&Connect..."_s,     u"&Pair..."_s, u"-"_s,
                              u"Pause"_s,           u"-"_s,        u"Stop"_s};
        QTRY_COMPARE(shownIn(*m_menu), all);
        QVERIFY(!entry(u"Collector 1.2.3"_s)->isEnabled());
        QVERIFY(entry(u"&Connect..."_s)->isEnabled());
        QVERIFY(!entry(u"&Connect..."_s)->isCheckable());
        QVERIFY(entry(u"Pause"_s)->isCheckable());
        const QList<QAction *> actions = m_menu->actions();
        for (const QAction *action : actions)
            QVERIFY(action->isSeparator() || action->menuRole() == QAction::NoRole);
    }

    void clicks()
    {
        startApp();
        open();
        QTRY_VERIFY(entry(u"&Pair..."_s));
        entry(u"&Pair..."_s)->trigger();
        QTRY_COMPARE(m_pairs, 1);
        QCOMPARE(m_connects, 0);
        entry(u"Pause"_s)->trigger();
        QTRY_COMPARE(m_on, true);
        open();
        QTRY_VERIFY(entry(u"Pause"_s) && entry(u"Pause"_s)->isChecked());
        entry(u"Pause"_s)->trigger();
        QTRY_COMPARE(m_on, false);
        entry(u"Stop"_s)->trigger();
        QTRY_COMPARE(m_stops, 1);
    }

    // The entries before it keep their numbers when one is hidden.
    void looksWhenItOpens()
    {
        startApp();
        open();
        QTRY_VERIFY(entry(u"&Pair..."_s));
        m_canPair = false;
        m_on.reset();
        open();
        QTRY_VERIFY(entry(u"&Connect..."_s) && !entry(u"&Pair..."_s));
        QVERIFY(!entry(u"Pause"_s)->isEnabled());
        entry(u"Stop"_s)->trigger();
        QTRY_COMPARE(m_stops, 1);
        QCOMPARE(m_pairs, 0);
    }

    // The settings of the UI lead to those of the app.
    void opensTheAppsSettings()
    {
        QVERIFY(!CollectorMenu::openSettings(*m_paths, u"notifications"_s, this));
        startApp();
        QVERIFY(CollectorMenu::openSettings(*m_paths, u"notifications"_s, this));
        QTRY_COMPARE(m_settingsPage, u"notifications"_s);
    }

    void switchThatFails()
    {
        startApp();
        m_problem = u"it did not work"_s;
        open();
        QTRY_VERIFY(entry(u"Pause"_s));
        entry(u"Pause"_s)->trigger();
        QTRY_VERIFY(m_tried);
        open();
        QTRY_VERIFY(entry(m_problem));
        QVERIFY(!entry(u"Pause"_s)->isChecked());
    }

    void withoutTheApp()
    {
        QCOMPARE(shownIn(*m_menu), noApp);
        open();
        QCOMPARE(shownIn(*m_menu), noApp);
        startApp();
        open();
        QTRY_VERIFY(entry(u"Stop"_s));
        m_host.reset();
        m_channel.reset();
        entry(u"Stop"_s)->trigger(); // nobody hears it
        open();
        QCOMPARE(shownIn(*m_menu), noApp);
        QCOMPARE(m_stops, 0);
    }

    // A headless Watcher.
    void withoutAMenu()
    {
        listen();
        open();
        QCOMPARE(shownIn(*m_menu), QStringList{u"Waiting for the collector's app..."_s});
        QTRY_COMPARE(shownIn(*m_menu), noApp);
        QCOMPARE(m_refused, 1);
    }

    void anAppThatGoesMeanwhile()
    {
        listen([](const QJsonObject &, const ProgramChannel::Answer &) {});
        open();
        m_channel.reset();
        QTRY_COMPARE(shownIn(*m_menu), noApp);
    }

    void isInTheMenuBar()
    {
        startApp();
        testing::RealPanels panels;
        const MainWindow window(*m_paths, panels.registry);
        auto *menu = window.findChild<CollectorMenu *>();
        QVERIFY(menu);
        QVERIFY(window.menuBar()->actions().contains(menu->menuAction()));
        emit menu->aboutToShow();
        QTRY_VERIFY(shownIn(*menu).contains(u"Stop"_s));
    }

private:
    void open() { emit m_menu->aboutToShow(); }

    QAction *entry(const QString &text) const
    {
        const QList<QAction *> actions = m_menu->actions();
        for (QAction *action : actions) {
            if (action->text() == text)
                return action;
        }
        return nullptr;
    }

    void listen(ProgramChannel::Handler handler = {})
    {
        m_refused = 0;
        if (!handler)
            handler = [this](const QJsonObject &, const ProgramChannel::Answer &answer) {
                ++m_refused;
                answer({{"ok"_L1, false}, {"error"_L1, "unknown"_L1}});
            };
        m_channel = std::make_unique<ProgramChannel>(*m_paths, App::Watcher, std::move(handler));
        QVERIFY(m_channel->listen(nullptr));
    }

    void startApp()
    {
        listen();
        Tray::Program program{.app = App::Watcher, .name = u"Collector"_s};
        program.look = [] {
            return TrayView{.health = TrayView::Health::Good, .lines = {u"A & B"_s}};
        };
        program.commands = {
            {.text = u"&Connect..."_s, .run = [this] { ++m_connects; }},
            {.text = {},
             .run = [this] { ++m_pairs; },
             .changingText = [this] { return m_canPair ? u"&Pair..."_s : QString(); }}};
        program.switches = {{.text = u"Pause"_s,
                             .state = [this] { return m_on; },
                             .set =
                                 [this](bool on) {
                                     m_tried = true;
                                     if (m_problem.isEmpty())
                                         m_on = on;
                                     return m_problem;
                                 }}};
        program.stopText = u"Stop"_s;
        program.stop = [this] { ++m_stops; };
        program.version = u"1.2.3"_s;
        program.openSettings = [this](const QString &page) { m_settingsPage = page; };
        m_tried = false;
        m_host = std::make_unique<MenuHost>(*m_channel, std::move(program));
    }

    std::unique_ptr<QTemporaryDir> m_folder;
    std::unique_ptr<AppPaths> m_paths;
    std::unique_ptr<ProgramChannel> m_channel;
    std::unique_ptr<MenuHost> m_host;
    std::unique_ptr<CollectorMenu> m_menu;
    QString m_settingsPage;
    std::optional<bool> m_on;
    bool m_canPair = true;
    bool m_tried = false;
    QString m_problem;
    int m_refused = 0;
    int m_connects = 0;
    int m_pairs = 0;
    int m_stops = 0;
};

QTEST_MAIN(CollectorMenuTest)
#include "tst_collectormenu.moc"
