// The filters around the panels: the dashboard's, and the quick filters of the toolbar.
#include "LivePanels.h"
#include "platform/core/AppPaths.h"
#include "ui/AppToolBar.h"
#include "ui/MainWindow.h"
#include "ui/dashboard/DashboardStore.h"
#include "ui/dashboard/DashboardTabBar.h"
#include "ui/data/PanelSettings.h"
#include "ui/panels/ActivityPanel.h"
#include "ui/panels/SessionListPanel.h"
#include "ui/sessions/PanelSettingsDialog.h"
#include "ui/sessions/ValueChip.h"
#include "ui/style/MessageView.h"

#include <QCheckBox>
#include <QContextMenuEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QJsonArray>
#include <QJsonObject>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTest>
#include <QToolButton>

#include <algorithm>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;

class OuterFiltersTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { QApplication::setStyle(new AppStyle); }

    void init()
    {
        live = std::make_unique<LivePanels>();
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
        live->board().apply(events);
        folder = std::make_unique<QTemporaryDir>();
        window = std::make_unique<MainWindow>(AppPaths(folder->path()), live->panels.registry,
                                              &live->data());
        window->resize(1500, 800);
        window->start();
        QVERIFY(QTest::qWaitForWindowExposed(window.get()));
        QVERIFY(live->connect());
        QTRY_COMPARE(titles(), all);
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
        QTRY_COMPARE(entries(feed), 3);
        const QJsonObject before = sessions()->settings();
        auto *button = window->findChild<QToolButton *>("quickFilter-project");
        auto *clear = window->findChild<QToolButton *>("clearQuickFilters");
        QVERIFY(button && button->isVisible() && !clear->isVisible());
        QCOMPARE(button->text(), QStringLiteral("Project"));

        button->click();
        QWidget *popup = windowNamed("quickFilterPopup");
        QVERIFY(popup);
        ValueChip *shop = chipOf(popup, "example/shop");
        QVERIFY(shop && chipOf(popup, "example/site"));
        QVERIFY(!chipOf(popup, "laptop")); // of its field alone
        shop->click();
        QCOMPARE(titles(), (QStringList{"example/shop", "Second", "First"}));
        QTRY_COMPARE(entries(feed), 2);
        QCOMPARE(button->text(), QStringLiteral("example/shop"));
        QVERIFY(clear->isVisible());
        shop->click(); // left out
        QCOMPARE(titles(), (QStringList{"example/site", "Third"}));
        QTRY_COMPARE(entries(feed), 1);
        popup->close();

        QCOMPARE(sessions()->settings(), before);
        QCOMPARE(activity->settings(), FilterSettings().toJson());
        QVERIFY(filterButton()->toolTip().contains("not example/shop"));

        // With the panel's own filter, only what both let in.
        sessions()->setSettings(only("project", "example/shop"));
        QCOMPARE(titles(), QStringList());
        const auto says = [this] { // what is there in place of the list
            const auto *message = sessions()->findChild<MessageView *>("emptyPanel");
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
        QTRY_COMPARE(entries(feed), 3);
        QVERIFY(!clear->isVisible());
        QCOMPARE(button->text(), QStringLiteral("Project"));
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
        const std::unique_ptr<PanelWidget> alone = live->make("sessions");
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
        QCOMPARE(titles(), (QStringList{"example/site", "Third"}));
        QVERIFY(button->toolTip().contains("example/site"));
        QCOMPARE(sessions()->settings(), SessionListSettings().toJson());

        // On top of it, a panel's own.
        sessions()->setSettings(only("project", "example/shop"));
        QCOMPARE(titles(), QStringList());
        // Without it, the panel shows what its own lets in. The quick filters still count.
        QJsonObject without = only("project", "example/shop");
        without.insert("dashboard_filter", false);
        sessions()->setSettings(without);
        QCOMPARE(titles(), (QStringList{"example/shop", "Second", "First"}));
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
        auto *tabs = window->findChild<DashboardTabBar *>();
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
        const PanelSettingsDialog ofList(live->data(), list, nullptr);
        auto *follows = ofList.findChild<QCheckBox *>("dashboardFilter");
        QVERIFY(follows && follows->isChecked());
        QVERIFY(!ofList.settings().toJson().contains("dashboard_filter"));
        follows->click();
        const QJsonObject kept = ofList.settings().toJson();
        QCOMPARE(kept.value("dashboard_filter"), QJsonValue(false));
        QVERIFY(!SessionListSettings::fromJson(kept).usesDashboardFilter);

        const FilterSettings without = FilterSettings::fromJson({{"dashboard_filter", false}});
        const PanelSettingsDialog ofFeed(live->data(), without, {}, nullptr);
        QVERIFY(!ofFeed.findChild<QCheckBox *>("dashboardFilter")->isChecked());
        QCOMPARE(ofFeed.filterSettings().toJson(), without.stored);
    }

private:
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

    const QStringList all{"example/shop", "Second", "First", "example/site", "Third"};
    std::unique_ptr<LivePanels> live;
    std::unique_ptr<QTemporaryDir> folder;
    std::unique_ptr<MainWindow> window;
};

QTEST_MAIN(OuterFiltersTest)
#include "tst_outerfilters.moc"
