// A panel that uses the filter of another panel of its dashboard.
#include "InMemoryPanels.h"
#include "platform/core/AppPaths.h"
#include "ui/MainWindow.h"
#include "ui/dashboard/Dashboard.h"
#include "ui/dashboard/DashboardStore.h"
#include "ui/data/PanelSettings.h"
#include "ui/panels/ActivityPanel.h"
#include "ui/panels/SessionCountsPanel.h"
#include "ui/panels/SessionListPanel.h"
#include "ui/panels/UsagePanel.h"
#include "ui/sessions/FilterForm.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QJsonArray>
#include <QLabel>
#include <QPushButton>
#include <QTemporaryDir>
#include <QToolButton>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;

class FilterFromTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { QApplication::setStyle(new AppStyle); }

    // Two sessions of "example/shop", and one of "example/site".
    void init()
    {
        live = std::make_unique<InMemoryPanels>();
        folder = std::make_unique<QTemporaryDir>();
        Script one("one");
        Script two("two");
        Script three("three", "example/site");
        live->board().apply({one.start(live->now() - 9min), two.start(live->now() - 8min),
                             three.start(live->now() - 5min)});
        window =
            std::make_unique<MainWindow>(AppPaths(folder->path()), live->registry, &live->data());
        window->resize(1500, 800);
        window->start();
        QVERIFY(live->connect());
        window->show();
        QVERIFY(waitForWindowExposed(window.get()));
        window->closeTab(window->current());
    }

    void cleanup()
    {
        window.reset();
        live.reset();
    }

    void followsTheOther()
    {
        const QString id =
            add({cell("a", "sessions", shopOnly()), cell("b", "counts", from("a", siteOnly()))});
        QCOMPARE(counts()->counts(), QStringLiteral("2"));
        QVERIFY(toolTip(counts()).contains("example/shop"));
        QVERIFY(toolTip(counts()).contains("panel \"Sessions\""));
        // Its own is kept.
        QCOMPARE(counts()->settings().value("filter").toObject(),
                 siteOnly().value("filter").toObject());

        set(id, "a", "sessions", siteOnly());
        QCOMPARE(counts()->counts(), QStringLiteral("1"));
        set(id, "a", "sessions", {});
        QCOMPARE(counts()->counts(), QStringLiteral("3"));
        set(id, "b", "counts", siteOnly()); // its own again
        QCOMPARE(counts()->counts(), QStringLiteral("1"));
        set(id, "a", "sessions", shopOnly());
        QCOMPARE(counts()->counts(), QStringLiteral("1"));
    }

    // And Undo, which brings that one back, brings its filter back too.
    void usesItsOwnOnceTheOtherIsDeleted()
    {
        const QString id =
            add({cell("a", "sessions", shopOnly()), cell("b", "counts", from("a", siteOnly()))});
        QCOMPARE(counts()->counts(), QStringLiteral("2"));
        window->store().setLayout(id, cell("b", "counts", from("a", siteOnly())));
        QCOMPARE(counts()->counts(), QStringLiteral("1"));
        QVERIFY(toolTip(counts()).contains("example/site"));
        window->store().undo(id);
        QCOMPARE(counts()->counts(), QStringLiteral("2"));
    }

    void followsThroughAThird()
    {
        const QString id = add({cell("a", "sessions", shopOnly()), cell("c", "activity", from("a")),
                                cell("b", "counts", from("c"))});
        QCOMPARE(counts()->counts(), QStringLiteral("2"));
        set(id, "a", "sessions", siteOnly());
        QCOMPARE(counts()->counts(), QStringLiteral("1"));
        set(id, "c", "activity", {});
        QCOMPARE(counts()->counts(), QStringLiteral("3"));
    }

    // A file can have it, though the dialog does not offer it.
    void aCircleUsesTheirOwn()
    {
        const QString id = add({cell("a", "sessions", from("b", shopOnly())),
                                cell("b", "counts", from("a", siteOnly()))});
        QCOMPARE(list()->counts(), QStringLiteral("2"));
        QCOMPARE(counts()->counts(), QStringLiteral("1"));
        set(id, "a", "sessions", from("a", shopOnly())); // itself
        QCOMPARE(list()->counts(), QStringLiteral("2"));
        QCOMPARE(counts()->counts(), QStringLiteral("2"));
    }

    // With whether the dashboard's counts, and the hidden sessions.
    void takesAllOfTheFilter()
    {
        live->board().setArchived(Script("two").key(), true);
        QJsonObject settings = shopOnly();
        const QString id = add({cell("a", "sessions", settings), cell("b", "counts", from("a"))},
                               siteOnly().value("filter").toObject());
        QCOMPARE(counts()->counts(), QString());
        settings.insert("dashboard_filter", false);
        set(id, "a", "sessions", settings);
        QCOMPARE(counts()->counts(), QStringLiteral("1"));
        settings.insert("archived", true);
        set(id, "a", "sessions", settings);
        QTRY_COMPARE(counts()->counts(), QStringLiteral("2"));

        // The list too, whose settings keep their own.
        set(id, "b", "counts", settings);
        set(id, "a", "sessions", from("b"));
        QTRY_COMPARE(list()->counts(), QStringLiteral("2"));
        QVERIFY(!list()->settings().value("archived").toBool());
    }

    // Of a filter over sessions, the usage has only the account and the agent.
    void onlyThePartThatCounts()
    {
        add({cell("a", "sessions", shopOnly()), cell("u", "usage", from("a"))});
        QVERIFY(!toolTip(panel<UsagePanel>()).contains("example/shop"));
    }

    void choosesInTheDialog()
    {
        add({cell("a", "sessions", shopOnly()), cell("c", "activity", from("b")),
             cell("b", "counts", siteOnly())});
        QStringList offered;
        QString hint;
        bool wasOn = false;
        bool isOff = false;
        inDialog("panelSettingsDialog", [&](QWidget *dialog) {
            auto *choice = dialog->findChild<QComboBox *>("filterFrom");
            for (int i = 0; i < choice->count(); ++i)
                offered << choice->itemText(i);
            const auto *form = dialog->findChild<FilterForm *>();
            const auto *clear = dialog->findChild<QPushButton *>("clearFilter");
            wasOn = form->isEnabled() && clear->isEnabled();
            choice->setCurrentIndex(1);
            isOff = !form->isEnabled() && !clear->isEnabled() &&
                    !dialog->findChild<QCheckBox *>("ignoresDashboard")->isEnabled();
            hint = dialog->findChild<QLabel *>("filterHint")->text();
            qobject_cast<QDialog *>(dialog)->accept();
        });
        counts()->edit();
        // Not the activity, whose filter is this panel's.
        QCOMPARE(offered, (QStringList{"Its own", "That of \"Sessions\""}));
        QVERIFY(wasOn);
        QVERIFY(isOff);
        QVERIFY(hint.contains("example/shop"));
        QCOMPARE(counts()->settings().value("filter_from").toString(), QStringLiteral("a"));
        QCOMPARE(counts()->settings().value("filter"), siteOnly().value("filter"));
        QCOMPARE(counts()->counts(), QStringLiteral("2"));

        inDialog("panelSettingsDialog", [](QWidget *dialog) {
            dialog->findChild<QComboBox *>("filterFrom")->setCurrentIndex(0);
            qobject_cast<QDialog *>(dialog)->accept();
        });
        counts()->edit();
        QVERIFY(!counts()->settings().contains("filter_from"));
        QCOMPARE(counts()->counts(), QStringLiteral("1"));
    }

    // A dialog with one page has it too.
    void choosesInTheDialogOfTheUsage()
    {
        add({cell("a", "sessions", {}), cell("u", "usage", {})});
        inDialog("usageSettingsDialog", [](QWidget *dialog) {
            dialog->findChild<QComboBox *>("filterFrom")->setCurrentIndex(1);
            qobject_cast<QDialog *>(dialog)->accept();
        });
        panel<UsagePanel>()->edit();
        QCOMPARE(panel<UsagePanel>()->settings().value("filter_from").toString(),
                 QStringLiteral("a"));
    }

    // To read only, beside the panel's own.
    void theDialogShowsTheDashboardsFilter()
    {
        add({cell("b", "counts", {})}, shopOnly().value("filter").toObject());
        QString before;
        QString after;
        inDialog("panelSettingsDialog", [&](QWidget *dialog) {
            const auto *text = dialog->findChild<QLabel *>("dashboardFilterText");
            before = text->text();
            dialog->findChild<QCheckBox *>("ignoresDashboard")->click();
            after = text->text();
            qobject_cast<QDialog *>(dialog)->reject();
        });
        counts()->edit();
        QVERIFY(before.contains("example/shop") && before.contains("counts too"));
        QVERIFY(after.contains("example/shop") && after.contains("ignored"));

        add({cell("b", "counts", {})});
        bool hasText = true;
        inDialog("panelSettingsDialog", [&](QWidget *dialog) {
            hasText = dialog->findChild<QLabel *>("dashboardFilterText");
            qobject_cast<QDialog *>(dialog)->reject();
        });
        counts()->edit();
        QVERIFY(!hasText);
    }

    // The copy of a dashboard has other IDs.
    void aCopyFollowsItsOwnPanel()
    {
        Dashboard original;
        original.layout = split({cell("a", "sessions", {}), cell("b", "counts", from("a")),
                                 cell("c", "activity", from("gone"))});
        const Dashboard copy = withNewIds(original);
        const auto at = [&copy](std::size_t place) { return *copy.layout.children[place].panel; };
        QVERIFY(at(0).id != QStringLiteral("a"));
        QCOMPARE(at(1).settings.value("filter_from").toString(), at(0).id);
        QCOMPARE(at(2).settings.value("filter_from").toString(), QStringLiteral("gone"));
    }

private:
    static QJsonObject shopOnly() { return only("example/shop"); }
    static QJsonObject siteOnly() { return only("example/site"); }
    static QJsonObject only(const QString &project)
    {
        return {
            {"filter", QJsonObject{{"project", QJsonObject{{"include", QJsonArray{project}}}}}}};
    }
    static QJsonObject from(const QString &panel, QJsonObject settings = {})
    {
        settings.insert("filter_from", panel);
        return settings;
    }
    static LayoutNode cell(const QString &id, const QString &type, const QJsonObject &settings)
    {
        LayoutNode node;
        node.panel = Panel{id, type, QString(), settings};
        return node;
    }
    static LayoutNode split(const std::vector<LayoutNode> &cells)
    {
        LayoutNode node;
        node.kind = LayoutNode::Kind::Split;
        node.children = cells;
        node.sizes.assign(cells.size(), 1.0);
        return node;
    }
    QString add(const std::vector<LayoutNode> &cells, const QJsonObject &filter = {})
    {
        Dashboard dashboard;
        dashboard.name = "Work";
        dashboard.filter = filter;
        dashboard.layout = split(cells);
        const QString id = window->store().add(dashboard);
        window->openDashboard(id);
        return id;
    }
    void set(const QString &dashboard, const QString &id, const QString &type,
             const QJsonObject &settings) const
    {
        window->store().setPanel(dashboard, Panel{id, type, QString(), settings});
    }
    template <typename Widget>
    Widget *panel() const
    {
        for (Widget *found : window->findChildren<Widget *>()) {
            if (found->isVisible())
                return found;
        }
        return nullptr;
    }
    SessionCountsPanel *counts() const { return panel<SessionCountsPanel>(); }
    SessionListPanel *list() const { return panel<SessionListPanel>(); }
    static QString toolTip(PanelWidget *panel)
    {
        return qobject_cast<QToolButton *>(panel->headerWidget())->toolTip();
    }

    std::unique_ptr<InMemoryPanels> live;
    std::unique_ptr<QTemporaryDir> folder;
    std::unique_ptr<MainWindow> window;
};

QTEST_MAIN(FilterFromTest)
#include "tst_filterfrom.moc"
