// The filters around the panels: the dashboard's, and the quick filters of the toolbar.
#include "InMemoryPanels.h"
#include "mirante/dashboard/DashboardDisplay.h"
#include "mirante/dashboard/DashboardStore.h"
#include "mirante/dashboard/DashboardTabBar.h"
#include "mirante/look/MessageView.h"
#include "platform/core/AppPaths.h"
#include "support/Wait.h"
#include "ui/AppToolBar.h"
#include "ui/MainWindow.h"
#include "ui/data/PanelSettings.h"
#include "ui/panels/ActivityPanel.h"
#include "ui/panels/SessionListPanel.h"
#include "ui/sessions/PanelSettingsDialog.h"
#include "ui/sessions/ValueChip.h"
#include "ui/style/Icons.h"

#include <QAccessible>
#include <QCheckBox>
#include <QContextMenuEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QJsonArray>
#include <QJsonObject>
#include <QLineEdit>
#include <QMainWindow>
#include <QMenu>
#include <QPushButton>
#include <QTemporaryDir>
#include <QToolButton>

#include <algorithm>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;

// A window with only the toolbar, as Windows and Linux show it unless told otherwise, and its text
// at `percent`.
class NamedToolBar
{
public:
    NamedToolBar(InMemoryPanels &live, int percent, ToolBarLook look = ToolBarLook::Names)
        : m_window(std::make_unique<QMainWindow>())
    {
        QFont font = m_window->font();
        font.setPointSizeF(QFontInfo(font).pointSizeF() * percent / 100);
        m_window->setFont(font);
        m_bar = new AppToolBar(live.data(), live.registry, m_display, m_window.get(), look);
        m_bar->addCommand(
            new QAction(icons::icon(icons::Icon::Settings), QStringLiteral("Settings..."), m_bar));
        m_window->addToolBar(m_bar);
        m_window->setCentralWidget(new QWidget);
        m_window->show();
        m_window->activateWindow();
    }

    AppToolBar *operator->() const { return m_bar; }
    QMainWindow *window() const { return m_window.get(); }
    // Without painting, which takes most of the time. It would not return if the layouts went on
    // asking for each other.
    void resize(int width) const
    {
        m_window->resize(width, 300);
        settle();
    }
    // Enough for every name, however wide the text is on this system.
    int wide() const { return std::max(3000, m_bar->sizeHint().width() + 20); }
    static void settle() { QCoreApplication::sendPostedEvents(nullptr, QEvent::LayoutRequest); }
    // In the order of the row.
    QList<QToolButton *> commands() const
    {
        QList<QToolButton *> buttons;
        for (QAction *action : m_bar->actions()) {
            if (auto *button = qobject_cast<QToolButton *>(m_bar->widgetForAction(action)))
                buttons << button;
        }
        return buttons;
    }
    const QToolButton *filter(const QString &field) const
    {
        return m_bar->findChild<QToolButton *>("quickFilter-" + field);
    }
    // The search is in sight, and nothing is behind the arrow at the end.
    bool showsAll() const
    {
        const auto *more = m_bar->findChild<QToolButton *>("qt_toolbar_ext_button");
        const QLineEdit *field = m_bar->searchField();
        return field->isVisible() && !(more && more->isVisible()) &&
               m_bar->rect().contains(field->geometry());
    }

private:
    mirante::DashboardDisplay m_display;
    std::unique_ptr<QMainWindow> m_window;
    AppToolBar *m_bar = nullptr;
};

class OuterFiltersTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { QApplication::setStyle(new mirante::AppStyle); }

    void init()
    {
        live = std::make_unique<InMemoryPanels>();
        const Time now = live->now();
        Script one("one");
        Script two("two");
        Script three("three", "example/site");
        QList<Event> events;
        const auto add = [&](Event event, const QString &title) {
            event.title = title;
            event.titleSource = TitleSource::Custom;
            events << event;
        };
        add(one.start(now - 50min), "First");
        add(two.start(now - 40min), "Second");
        add(three.start(now - 30min), "Third");
        // The feed has nothing of a session that only started.
        for (Script *script : {&one, &two, &three}) {
            Event summary = script->event(EventType::Summary, now - 20min);
            summary.id += "-summary"; // the tests go on counting without it
            summary.summary = "It works";
            summary.summarySource = SummarySource::Manual;
            events << summary;
        }
        live->board().apply(events);
        folder = std::make_unique<QTemporaryDir>();
        window =
            std::make_unique<MainWindow>(AppPaths(folder->path()), live->registry, &live->data());
        window->resize(1500, 800);
        window->start();
        QVERIFY(waitForWindowExposed(window.get()));
        QVERIFY(live->connect());
        QCOMPARE(titles(), all);
    }

    void cleanup()
    {
        window->close();
        window.reset();
        live.reset();
    }

    // They narrow every panel at once, and what the panels save stays as it was.
    void quickFilters()
    {
        auto *activity = window->findChild<ActivityPanel *>();
        auto *feed = window->findChild<RowListView *>("activityList");
        QVERIFY(showTab(window.get(), "Activity"));
        QCOMPARE(entries(feed), 3);
        const QJsonObject before = sessions()->settings();
        auto *button = window->findChild<QToolButton *>("quickFilter-project");
        auto *clear = window->findChild<QToolButton *>("clearQuickFilters");
        QVERIFY(button && button->isVisible());
        QVERIFY(clear->isVisible() && !clear->isEnabled()); // nothing to clear
        QCOMPARE(button->text(), QStringLiteral("Project"));

        button->click();
        QWidget *popup = windowNamed("quickFilterPopup");
        QVERIFY(popup);
        ValueChip *shop = chipOf(popup, "example/shop");
        QVERIFY(shop && chipOf(popup, "example/site"));
        QVERIFY(!chipOf(popup, "laptop")); // of its field alone
        shop->click();
        QCOMPARE(titles(), (QStringList{"shop", "Second", "First"}));
        QCOMPARE(entries(feed), 2);
        QCOMPARE(button->text(), QStringLiteral("shop"));
        QVERIFY(clear->isEnabled());
        shop->click(); // left out
        QCOMPARE(titles(), (QStringList{"site", "Third"}));
        QCOMPARE(entries(feed), 1);
        popup->close();

        QCOMPARE(sessions()->settings(), before);
        QCOMPARE(activity->settings(), FilterSettings().toJson());
        QVERIFY(filterButton()->toolTip().contains("not example/shop"));

        // With the panel's own filter, only what both let in.
        sessions()->setSettings(only("project", "example/shop"));
        QCOMPARE(titles(), QStringList());
        const auto says = [this] { // what is there in place of the list
            const auto *message = sessions()->findChild<mirante::MessageView *>("emptyPanel");
            return message && message->isVisible();
        };
        QVERIFY(!says()); // a filter is often empty
        sessions()->setSettings({});
        // Without one, it says why it is empty.
        SessionFilter nothing;
        nothing.project.include = {"nothing"};
        live->data().setQuickFilter(nothing);
        QVERIFY(says());

        clear->click();
        QCOMPARE(titles(), all);
        QCOMPARE(entries(feed), 3);
        QVERIFY(clear->isVisible() && !clear->isEnabled());
        QCOMPARE(button->text(), QStringLiteral("Project"));
    }

    // What I marked has a button too, with the collector's own names.
    void quickFilterOfTheMarks()
    {
        auto *button = window->findChild<QToolButton *>("quickFilter-switches");
        QVERIFY(button && button->isVisible());
        QCOMPARE(button->text(), QStringLiteral("Marked as"));
        QVERIFY(!button->icon().isNull());
        live->data().setSwitch(Script("two").key(), "favorite", true);
        QTRY_COMPARE(live->data().find(Script("two").key())->session.switches,
                     QStringList{"favorite"});

        button->click();
        QWidget *popup = windowNamed("quickFilterPopup");
        QVERIFY(popup);
        ValueChip *favorite = chipOf(popup, "favorite");
        QVERIFY(favorite && chipOf(popup, "ongoing"));
        QCOMPARE(popup->findChildren<ValueChip *>().size(),
                 live->data().attention().switches.size());
        favorite->click();
        QCOMPARE(titles(), (QStringList{"shop", "Second"}));
        QVERIFY(showTab(window.get(), "Activity"));
        QCOMPARE(entries(window->findChild<RowListView *>("activityList")), 1);
        QCOMPARE(button->text(), QStringLiteral("Favorite"));
        QCOMPARE(button->toolTip(), QStringLiteral("Marked as: Favorite"));
        favorite->click(); // left out
        QCOMPARE(titles(), (QStringList{"shop", "First", "site", "Third"}));
        QCOMPARE(button->text(), QStringLiteral("not Favorite"));

        // With a collector that has none there is nothing to choose, but what is chosen shows.
        const AttentionChoices before = live->data().attention();
        live->data().setAttentionChoices({});
        QVERIFY(button->isVisible());
        window->findChild<QToolButton *>("clearQuickFilters")->click();
        QVERIFY(!button->isVisible());
        live->data().setAttentionChoices(before);
        QVERIFY(button->isVisible());
        QCOMPARE(titles(), all);
    }

    // Of one value, so a click chooses it and no list opens.
    void quickFilterOfWhatIsActive()
    {
        auto *button = window->findChild<QToolButton *>("quickFilter-active");
        QVERIFY(button && button->isVisible());
        QCOMPARE(button->text(), QStringLiteral("Active now"));
        QVERIFY(!button->icon().isNull());
        Script two("two");
        two.start(live->now()); // its ID is that of the start in init()
        live->board().apply({two.turn(live->now())});
        QCOMPARE(live->data().find(two.key())->session.state, SessionState::Working);

        button->click();
        QVERIFY(!windowNamed("quickFilterPopup"));
        QCOMPARE(titles(), (QStringList{"shop", "Second"}));
        QCOMPARE(button->text(), QStringLiteral("active now"));
        button->click(); // left out
        QCOMPARE(titles(), (QStringList{"shop", "First", "site", "Third"}));
        QCOMPARE(button->text(), QStringLiteral("not active now"));
        button->click();
        QVERIFY(live->data().quickFilter().isEmpty());
        QCOMPARE(button->text(), QStringLiteral("Active now"));
    }

    // One set for the whole program, and none of it for the list under the bell.
    void everyWindowHasTheSame()
    {
        const QString dashboard = window->current();
        window->detach(dashboard);
        QWidget *detached = windowNamed("detachedWindow");
        QVERIFY(detached);
        SessionFilter filter;
        filter.machine.include = {"elsewhere"};
        live->data().setQuickFilter(filter);
        QCOMPARE(titles(detached), QStringList());
        QCOMPARE(detached->findChild<QToolButton *>("quickFilter-machine")->text(),
                 QStringLiteral("elsewhere"));
        QCOMPARE(window->findChild<QToolButton *>("quickFilter-machine")->text(),
                 QStringLiteral("elsewhere"));
        const std::unique_ptr<mirante::PanelWidget> alone = live->make("sessions");
        alone->show();
        QCOMPARE(alone->counts(), QStringLiteral("3"));
        window->putBack(dashboard);
    }

    // The buttons lose their names before the search goes out of sight. The widths come from the
    // toolbar's own, as the text is much wider on some systems.
    void quickFiltersInANarrowWindow()
    {
        auto *bar = window->findChild<AppToolBar *>();
        auto *button = window->findChild<QToolButton *>("quickFilter-status");
        const auto *filters = button->parentWidget();
        auto *field = bar->searchField();
        const int wide = bar->sizeHint().width();
        window->resize(std::max(wide + 20, 1500), 600);
#ifndef Q_OS_MACOS // icons only
        QTRY_COMPARE(button->toolButtonStyle(), Qt::ToolButtonTextBesideIcon);
#endif
        QVERIFY(button->isVisible() && field->isVisible());
        const int names = filters->sizeHint().width() - filters->minimumSizeHint().width();
        window->resize(wide - names - 100, 600); // the search gives up the 100
        QTRY_COMPARE(button->toolButtonStyle(), Qt::ToolButtonIconOnly);
        QVERIFY(button->isVisible() && field->isVisible());
        QVERIFY(window->rect().contains(field->mapTo(window.get(), field->rect().bottomRight())));
    }

    void searchStaysInANarrowWindow_data()
    {
        QTest::addColumn<int>("percent"); // of the usual size of the text
        for (const int percent : {100, 120, 135, 150, 170, 190, 220})
            QTest::addRow("%d%%", percent) << percent;
    }

    // With wide text the names of the commands go too, before the search does, and come back
    // where there is room. On macOS as well, with the look of the other systems.
    void searchStaysInANarrowWindow()
    {
        QFETCH(const int, percent);
        const NamedToolBar bar(*live, percent);
        const QLineEdit *field = bar->searchField();
        const QList<QToolButton *> commands = bar.commands();
        QCOMPARE(commands.size(), 9);
        const QToolButton *status = bar.filter("status");

        bar.resize(760);
        QVERIFY(bar.showsAll());
        QVERIFY(field->width() >= 150);
        QCOMPARE(status->toolButtonStyle(), Qt::ToolButtonIconOnly);
        for (QToolButton *button : commands) {
            if (percent >= 190)
                QCOMPARE(button->toolButtonStyle(), Qt::ToolButtonIconOnly);
            const QAccessibleInterface *told = QAccessible::queryAccessibleInterface(button);
            QVERIFY(told);
            QCOMPARE(told->text(QAccessible::Name), button->defaultAction()->iconText());
            QCOMPARE(button->toolTip(), button->defaultAction()->iconText());
        }

        bar.resize(bar.wide());
        QVERIFY(bar.showsAll());
        QCOMPARE(field->width(), 280);
        QCOMPARE(status->toolButtonStyle(), Qt::ToolButtonTextBesideIcon);
        for (const QToolButton *button : commands) {
            QCOMPARE(button->toolButtonStyle(), Qt::ToolButtonTextBesideIcon);
            QCOMPARE(button->width(), button->sizeHint().width()); // the whole name
        }
    }

    // What the toolbar shows follows from its width alone, whatever it showed before, and is right
    // before anything is painted.
    void toolbarAtEveryWidth()
    {
        const NamedToolBar bar(*live, 190);
        const QToolButton *status = bar.filter("status");
        const QToolButton *project = bar.filter("project");
        const QToolButton *pause = bar.commands().first();
        QLineEdit *field = bar->searchField();
        const auto shown = [&] {
            return QStringLiteral("pause %1, status %2, project %3, search %4")
                .arg(hasName(pause))
                .arg(hasName(status))
                .arg(hasName(project))
                .arg(field->width());
        };
        for (const bool hasFilter : {false, true}) {
            SessionFilter filter;
            if (hasFilter)
                filter.project.include = {"example/shop"};
            live->data().setQuickFilter(filter);
            const int wide = bar.wide();
            bar.resize(wide);
            field->setFocus();
            QTRY_VERIFY(field->hasFocus());
            QMap<int, QString> narrowing;
            bool wasNamed = true;
            // Not below the width at which searchStaysInANarrowWindow still finds room for all.
            for (int width = wide; width >= 760; width -= 20) {
                const QByteArray at = QByteArray::number(width);
                bar.window()->resize(width, 300);
                const QString first = shown();
                NamedToolBar::settle();
                narrowing.insert(width, shown());
                QCOMPARE(first, shown());
                QVERIFY2(bar.showsAll(), at);
                QVERIFY2(field->hasFocus(), at); // it was not hidden for a moment either
                QVERIFY2(!hasName(status) || hasName(pause), at); // the filters' go first
                QVERIFY2(wasNamed || !hasName(pause), at);
                wasNamed = hasName(pause);
            }
            QVERIFY(!wasNamed);
            for (const auto &[width, was] : narrowing.asKeyValueRange()) { // back to wide
                bar.resize(width);
                QCOMPARE(shown(), was);
            }
            QVERIFY(hasName(pause) && hasName(status));
        }
    }

    // As in the title bar of macOS: the quick filters have names where there is room, the commands
    // never.
    void toolbarOfIcons()
    {
        const NamedToolBar bar(*live, 100, ToolBarLook::IconsOnly);
        const QToolButton *status = bar.filter("status");
        const QToolButton *project = bar.filter("project");
        SessionFilter filter;
        filter.project.include = {"example/shop"};
        live->data().setQuickFilter(filter);
        bar.resize(bar.wide());
        QVERIFY(bar.showsAll());
        QVERIFY(hasName(status) && hasName(project));
        QCOMPARE(bar->searchField()->width(), 280);
        int width = bar.wide();
        for (; width > 400 && (bar.resize(width), hasName(status)); width -= 10) {
        }
        QVERIFY(!hasName(status));
        QVERIFY(hasName(project)); // what is chosen stays longer
        QVERIFY(bar.showsAll());
        for (; width > 300 && (bar.resize(width), hasName(project)); width -= 10) {
        }
        QVERIFY(!hasName(project));
        QVERIFY(bar.showsAll());
        for (const QToolButton *button : bar.commands())
            QCOMPARE(button->toolButtonStyle(), Qt::ToolButtonIconOnly);
    }

    // A change of what is in it counts too, without a resize.
    void toolbarFollowsItsButtons()
    {
        const NamedToolBar bar(*live, 100);
        const QToolButton *pause = bar.commands().first();
        QAction *settings = bar.commands().last()->defaultAction();
        settings->setVisible(false);
        int width = bar->sizeHint().width() + 20; // enough for every name on this system
        for (; width > 400 && (bar.resize(width), hasName(pause)); --width) {
        }
        QVERIFY(!hasName(pause));
        bar.resize(width + 1); // just enough
        QVERIFY(hasName(pause));
        settings->setVisible(true);
        QTRY_VERIFY(!hasName(pause));
        QVERIFY(bar.showsAll());
        settings->setVisible(false);
        QTRY_VERIFY(hasName(pause));
        live->data().setPaused(true); // "Resume Updates" is wider
        QTRY_VERIFY(!hasName(pause));
        QCOMPARE(pause->toolTip(), QStringLiteral("Resume Updates"));
        QVERIFY(bar.showsAll());
    }

    // The form stores it with the dashboard, its panels follow it, and one can do without it.
    void dashboardFilter()
    {
        const QString id = window->current();
        auto *button = window->findChild<QToolButton *>("dashboardFilterButton");
        QVERIFY(button && button->isVisible());
        bool done = false;
        inDialog("dashboardFilterDialog", [&](QWidget *dialog) {
            done = true;
            chipOf(dialog, "example/site")->click();
            dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        });
        button->click();
        QVERIFY(done);
        QCOMPARE(window->store().find(id)->filter, only("project", "example/site")["filter"]);
        QCOMPARE(titles(), (QStringList{"site", "Third"}));
        QVERIFY(button->toolTip().contains("example/site"));
        QCOMPARE(sessions()->settings(), SessionListSettings::ofNewList().toJson());

        // On top of it, a panel's own.
        sessions()->setSettings(only("project", "example/shop"));
        QCOMPARE(titles(), QStringList());
        // Without it, the panel shows what its own lets in. The quick filters still count.
        QJsonObject without = only("project", "example/shop");
        without.insert("dashboard_filter", false);
        sessions()->setSettings(without);
        QCOMPARE(titles(), (QStringList{"shop", "Second", "First"}));
        SessionFilter quick;
        quick.project.include = {"example/site"};
        live->data().setQuickFilter(quick);
        QCOMPARE(titles(), QStringList());
        live->data().setQuickFilter({});

        // Another dashboard has its own.
        window->newStandardDashboard();
        QVERIFY(window->current() != id);
        QVERIFY(window->store().find(window->current())->filter.isEmpty());
        QVERIFY(!button->toolTip().contains("example/site"));

        // Its own filter opens from the menu of its tab too, and that tab stays behind.
        auto *tabs = window->findChild<mirante::DashboardTabBar *>();
        const QPoint at = tabs->tabRect(tabs->indexOf(id)).center();
        QContextMenuEvent event(QContextMenuEvent::Mouse, at, tabs->mapToGlobal(at));
        QApplication::sendEvent(tabs, &event);
        auto *menu = tabs->findChild<QMenu *>("dashboardTabMenu");
        QVERIFY(menu);
        QString chosen;
        inDialog("dashboardFilterDialog", [&](QWidget *dialog) {
            chosen = chipOf(dialog, "example/site")->choice() == ValueChip::Choice::Only
                         ? "example/site"
                         : "another";
            chipOf(dialog, "laptop")->click();
            dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        });
        for (QAction *action : menu->actions()) {
            if (action->text() == "Dashboard Filter...")
                action->trigger();
        }
        menu->close();
        QTRY_VERIFY(!chosen.isEmpty());
        QCOMPARE(chosen, QStringLiteral("example/site"));
        QTRY_VERIFY(window->store().find(id)->filter.contains("machine"));
        QVERIFY(window->store().find(window->current())->filter.isEmpty());
    }

    void theSwitchInThePanelsForm()
    {
        const SessionListSettings list;
        FilterAround around;
        around.dashboard = {{"shop", false}, {"laptop", true}};
        const PanelSettingsDialog ofList(live->data(), list, nullptr, {}, around);
        auto *uses = ofList.findChild<QCheckBox *>("usesDashboardFilter");
        QVERIFY(uses && uses->isChecked());
        QVERIFY(!ofList.settings().toJson().contains("dashboard_filter"));
        uses->click();
        const QJsonObject kept = ofList.settings().toJson();
        QCOMPARE(kept.value("dashboard_filter"), QJsonValue(false));
        QVERIFY(!SessionListSettings::fromJson(kept).usesDashboardFilter);

        const FilterSettings without = FilterSettings::fromJson({{"dashboard_filter", false}});
        const PanelSettingsDialog ofFeed(live->data(), without, {}, nullptr, {}, around);
        QVERIFY(!ofFeed.findChild<QCheckBox *>("usesDashboardFilter")->isChecked());
        QCOMPARE(ofFeed.filterSettings().toJson(), without.stored);
    }

private:
    static bool hasName(const QToolButton *button)
    {
        return button->toolButtonStyle() == Qt::ToolButtonTextBesideIcon;
    }
    static QJsonObject only(const QString &field, const QString &value)
    {
        return {{"filter", QJsonObject{{field, QJsonObject{{"include", QJsonArray{value}}}}}}};
    }
    static ValueChip *chipOf(const QWidget *widget, const QString &value)
    {
        for (ValueChip *chip : widget->findChildren<ValueChip *>()) {
            if (chip->value() == value)
                return chip;
        }
        return nullptr;
    }
    // The lines of the feed that are no day.
    static int entries(const RowListView *feed)
    {
        const auto *model = qobject_cast<const ActivityModel *>(feed->model());
        int count = 0;
        for (int row = 0; row < model->rowCount(); ++row)
            count += model->at(model->index(row, 0))->isDay() ? 0 : 1;
        return count;
    }
    SessionListPanel *sessions() const { return window->findChild<SessionListPanel *>(); }
    QToolButton *filterButton() const
    {
        return qobject_cast<QToolButton *>(sessions()->headerWidget());
    }
    QStringList titles(const QWidget *in = nullptr) const
    {
        const auto *list = (in ? in : window.get())->findChild<RowListView *>("sessionList");
        QStringList texts;
        for (int row = 0; row < list->model()->rowCount(); ++row)
            texts << list->model()->index(row, 0).data().toString();
        return texts;
    }

    const QStringList all{"shop", "Second", "First", "site", "Third"};
    std::unique_ptr<InMemoryPanels> live;
    std::unique_ptr<QTemporaryDir> folder;
    std::unique_ptr<MainWindow> window;
};

QTEST_MAIN(OuterFiltersTest)
#include "tst_outerfilters.moc"
