// Copied from tests/layout/tst_layout_editor.cpp of mirante-core
// (https://github.com/rrgmc/mirante-core), and adapted.
// Copyright (c) 2026 Rangel Reale, MIT license: licenses/mirante-core.txt
#include "FakePanels.h"
#include "dialogs/ColorChooser.h"
#include "platform/core/PrivateFiles.h"
#include "support/Wait.h"
#include "ui/dashboard/DashboardStore.h"
#include "ui/dashboard/LayoutEditor.h"
#include "ui/dashboard/SessionDashboardRules.h"
#include "ui/layout/CellFactory.h"
#include "ui/layout/LayoutView.h"
#include "ui/panels/PanelDialog.h"

#include <QCheckBox>
#include <QJsonDocument>
#include <QLineEdit>
#include <QMenu>
#include <QPointer>
#include <QSignalSpy>
#include <QTemporaryDir>

using namespace highraven;
using Kind = LayoutNode::Kind;
using Cell = LayoutEditor::CellCommand;
using Tab = LayoutEditor::TabCommand;

namespace
{

class PlainFactory : public CellFactory
{
public:
    QWidget *createCell(const std::optional<Panel> & /*panel*/, QWidget *parent) override
    {
        return new QWidget(parent);
    }
};

// a | tabs [ b "Second", (c / empty) "Both" ]
LayoutNode sample()
{
    LayoutNode tabs;
    tabs.kind = Kind::Tabs;
    tabs.children = {panelCell("b", "beta"), splitOf({panelCell("c"), LayoutNode()}, Qt::Vertical)};
    tabs.titles = {"Second", "Both"};
    return splitOf({panelCell("a"), tabs});
}

QByteArray json(const LayoutNode &tree)
{
    return QJsonDocument(layoutToJson(tree)).toJson();
}

DropTarget center(const NodePath &path)
{
    return {path, {}};
}

DropTarget edge(const NodePath &path, Edge side)
{
    DropTarget target{path, {}};
    target.zone.kind = DropZone::Kind::Edge;
    target.zone.edge = side;
    return target;
}

DropTarget tabBar(const NodePath &path, int index)
{
    DropTarget target{path, {}};
    target.zone.kind = DropZone::Kind::TabBar;
    target.zone.tabIndex = index;
    return target;
}

DropTarget replace(const NodePath &path)
{
    DropTarget target{path, {}};
    target.zone.kind = DropZone::Kind::Replace;
    return target;
}

DragPayload added(const QString &type)
{
    return {type, std::nullopt};
}

DragPayload moved(const QString &dashboard, const NodePath &path, const QString &panel)
{
    return {QString(), DragSource{dashboard, path, panel}};
}

} // namespace

class LayoutEditorTest : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        folder = std::make_unique<QTemporaryDir>();
        registry = std::make_unique<PanelRegistry>();
        addFakePanels(*registry);
        store = std::make_unique<DashboardStore>(folder->path(), sessionDashboardRules(),
                                                 ensurePrivateFolder);
        Dashboard dashboard;
        dashboard.name = "Work";
        dashboard.layout = sample();
        work = store->add(dashboard);
        dashboard.name = "Other";
        dashboard.layout = panelCell("z");
        other = store->add(dashboard);
        editor = std::make_unique<LayoutEditor>(*store, *registry);
    }

    void cleanup()
    {
        editor.reset();
        store.reset();
    }

    // Commands

    void splits()
    {
        editor->cellCommand(work, {1, 0}, Cell::SplitDown);
        const LayoutNode split = node({1, 0});
        QCOMPARE(split.kind, Kind::Split);
        QCOMPARE(split.dir, Qt::Vertical);
        QCOMPARE(panel({1, 0, 0}), QStringLiteral("b"));
        QVERIFY(!node({1, 0, 1}).panel);

        // Into the split that is already there.
        editor->cellCommand(work, {0}, Cell::SplitRight);
        QCOMPARE(tree().children.size(), std::size_t(3));
        QVERIFY(!node({1}).panel);
    }

    void wrapInTabsNamesTheTab()
    {
        editor->cellCommand(work, {0}, Cell::WrapInTabs);
        QCOMPARE(node({0}).kind, Kind::Tabs);
        QCOMPARE(node({0}).titles, std::vector<QString>{"Alpha"});
        // Again would only nest another bar.
        const LayoutNode before = tree();
        editor->cellCommand(work, {0, 0}, Cell::WrapInTabs);
        QCOMPARE(json(tree()), json(before));
    }

    void addTab()
    {
        editor->cellCommand(work, {0}, Cell::AddTab);
        QCOMPARE(node({0}).kind, Kind::Tabs);
        QCOMPARE(node({0}).titles, (std::vector<QString>{"Alpha", ""}));
        QCOMPARE(node({0}).current, 1);
        // A panel put in the empty tab names it.
        QVERIFY(editor->drop(work, center({0, 1}), added("beta")));
        QCOMPARE(node({0}).titles, (std::vector<QString>{"Alpha", "Beta"}));
    }

    void duplicate()
    {
        Panel a = *node({0}).panel;
        a.settings = {{"filter", "x"}};
        a.title = "Mine";
        a.color = "#14b8a6";
        store->setPanel(work, a);
        editor->cellCommand(work, {0}, Cell::Duplicate);
        QCOMPARE(tree().children.size(), std::size_t(3));
        const Panel copy = *node({1}).panel;
        QVERIFY(copy.id != "a" && !copy.id.isEmpty());
        QCOMPARE(copy.settings, a.settings);
        QCOMPARE(copy.title, a.title);
        QCOMPARE(copy.color, a.color);

        // One in a tab gets the next tab.
        editor->cellCommand(work, {2, 0}, Cell::Duplicate);
        QCOMPARE(node({2}).titles, (std::vector<QString>{"Second", "Beta", "Both"}));
        // An empty cell has nothing to copy.
        const LayoutNode before = tree();
        editor->cellCommand(work, {2, 2, 1}, Cell::Duplicate);
        QCOMPARE(json(tree()), json(before));
    }

    void clearAndRemove()
    {
        editor->cellCommand(work, {0}, Cell::ClearCell);
        QVERIFY(!node({0}).panel);
        editor->cellCommand(work, {0}, Cell::RemoveCell);
        QCOMPARE(tree().kind, Kind::Tabs);
        store->undo(work);
        store->undo(work);
        QCOMPARE(json(tree()), json(sample()));

        const LayoutNode before = tree();
        editor->cellCommand(work, {7}, Cell::RemoveCell);
        editor->cellCommand("nothing", {0}, Cell::RemoveCell);
        QCOMPARE(json(tree()), json(before));
    }

    void tabCommands()
    {
        editor->tabCommand(work, {1}, 0, Tab::AddTab);
        QCOMPARE(node({1}).titles, (std::vector<QString>{"Second", "", "Both"}));
        editor->tabCommand(work, {1}, 1, Tab::Delete);
        editor->tabCommand(work, {1}, 0, Tab::MoveRight);
        QCOMPARE(node({1}).titles, (std::vector<QString>{"Both", "Second"}));
        editor->tabCommand(work, {1}, 1, Tab::MoveRight); // already the last
        editor->tabCommand(work, {1}, 1, Tab::MoveLeft);
        QCOMPARE(node({1}).titles, (std::vector<QString>{"Second", "Both"}));
        editor->renameTab(work, {1}, 0, "First");
        QCOMPARE(node({1}).titles.front(), QStringLiteral("First"));

        // Only a group of one ungroups.
        editor->tabCommand(work, {1}, 0, Tab::Ungroup);
        QCOMPARE(node({1}).kind, Kind::Tabs);
        editor->tabCommand(work, {1}, 1, Tab::Delete);
        editor->tabCommand(work, {1}, 0, Tab::Ungroup);
        QCOMPARE(panel({1}), QStringLiteral("b"));
    }

    void panelDialog()
    {
        const PanelDialog dialog({"Mine", "#EC4899"});
        auto *title = dialog.findChild<QLineEdit *>("panelTitle");
        QVERIFY(title);
        QCOMPARE(dialog.look(), (PanelLook{"Mine", "#ec4899"}));
        title->setText("  Spaced  ");
        QCOMPARE(dialog.look().title, QStringLiteral("Spaced"));
        auto *hides = dialog.findChild<QCheckBox *>("hidesHeader");
        QVERIFY(hides && !hides->isChecked());
        hides->click();
        QVERIFY(dialog.look().hidesHeader);
        const PanelDialog hidden({"Mine", {}, true});
        QVERIFY(hidden.findChild<QCheckBox *>("hidesHeader")->isChecked());

        // The background is a color, or follows the window's.
        const PanelDialog follows({"Mine", {}, false, "window"});
        QCOMPARE(follows.look().background, QStringLiteral("window"));
        auto *background = follows.findChild<ColorChooser *>("panelBackground");
        background->setColor("#D0E2F7");
        QCOMPARE(follows.look().background, QStringLiteral("#d0e2f7"));
        background->setColor("window");
        QCOMPARE(follows.look().background, QStringLiteral("window"));
        background->setColor({});
        QCOMPARE(follows.look(), (PanelLook{"Mine", {}}));

        // Without a title nothing stands in for it.
        const PanelDialog plain({});
        QCOMPARE(plain.look(), PanelLook());
        QVERIFY(plain.findChild<QLineEdit *>("panelTitle")->placeholderText().isEmpty());
    }

    // Drops

    void addsAPanel()
    {
        QVERIFY(editor->drop(work, center({1, 1, 1}), added("beta")));
        const Panel added1 = *node({1, 1, 1}).panel;
        QCOMPARE(added1.type, QStringLiteral("beta"));
        QVERIFY(!added1.id.isEmpty());
        QCOMPARE(added1.settings.value("new").toBool(), true); // the type's own defaults

        QVERIFY(editor->drop(work, edge({0}, Edge::Top), added("beta")));
        QCOMPARE(node({0}).dir, Qt::Vertical);
        QCOMPARE(node({0, 0}).panel->type, QStringLiteral("beta"));
        QCOMPARE(panel({0, 1}), QStringLiteral("a"));

        QVERIFY(editor->drop(work, tabBar({1}, 1), added("alpha")));
        QCOMPARE(node({1}).titles, (std::vector<QString>{"Second", "Alpha", "Both"}));

        QVERIFY(editor->drop(work, replace({1, 0}), added("alpha")));
        QCOMPARE(node({1, 0}).panel->type, QStringLiteral("alpha"));
        QVERIFY(!layout::findPanel(tree(), "b"));

        // A tab in the center of a cell with a panel.
        QVERIFY(editor->drop(other, center({}), added("beta")));
        QCOMPARE(store->layout(other)->titles, (std::vector<QString>{"Alpha", "Beta"}));
    }

    void refuses()
    {
        const LayoutNode before = tree();
        QVERIFY(!editor->drop(work, center({0}), added("gamma")));
        QVERIFY(!editor->drop(work, center({9}), added("beta")));
        QVERIFY(!editor->drop(work, tabBar({1}, 9), added("beta")));
        QVERIFY(!editor->drop(work, tabBar({0}, 0), added("beta")));
        QVERIFY(!editor->drop(work, replace({1}), added("beta")));
        QVERIFY(!editor->drop("nothing", center({0}), added("beta")));
        // Onto itself, and from where something else is by now.
        QVERIFY(!editor->drop(work, center({0}), moved(work, {0}, "a")));
        QVERIFY(!editor->drop(work, center({1, 0}), moved(work, {0}, "gone")));
        QCOMPARE(json(tree()), json(before));
        QVERIFY(!store->canUndo(work));
    }

    void movesWithinADashboard()
    {
        // Into a tab, which is named after it; the split of one that is left goes.
        QVERIFY(editor->drop(work, tabBar({1}, 0), moved(work, {0}, "a")));
        QCOMPARE(tree().kind, Kind::Tabs);
        QCOMPARE(tree().titles, (std::vector<QString>{"Alpha", "Second", "Both"}));
        store->undo(work);

        // A whole tab group.
        QVERIFY(editor->drop(work, edge({0}, Edge::Left), moved(work, {1}, QString())));
        QCOMPARE(node({0}).kind, Kind::Tabs);
        QCOMPARE(panel({1}), QStringLiteral("a"));
    }

    void tabKeepsItsCountInAnotherDashboard()
    {
        editor->setTabCounted(work, {1}, 0, true);
        QVERIFY(editor->drop(other, center({}), moved(work, {1, 0}, "b")));
        QCOMPARE(store->layout(other)->counted, (std::vector<bool>{false, true}));
        // Not one that is in no tab there.
        store->undo(other);
        QVERIFY(editor->drop(other, replace({}), moved(work, {1, 0}, "b")));
        QCOMPARE(store->layout(other)->kind, Kind::Cell);
    }

    void movesBetweenDashboards()
    {
        QVERIFY(editor->drop(other, center({}), moved(work, {1, 0}, "b")));
        QVERIFY(!layout::findPanel(tree(), "b"));
        const LayoutNode target = *store->layout(other);
        QCOMPARE(target.kind, Kind::Tabs);
        QCOMPARE(target.titles, (std::vector<QString>{"Alpha", "Second"})); // its tab's title
        QCOMPARE(target.children[1].panel->id, QStringLiteral("b"));
        // One undo step for both.
        store->undo(other);
        QCOMPARE(json(tree()), json(sample()));
        QCOMPARE(json(*store->layout(other)), json(panelCell("z")));

        // Only a panel goes to another dashboard.
        QVERIFY(!editor->drop(other, center({}), moved(work, {1}, QString())));
        QVERIFY(!editor->drop(other, center({}), moved(work, {1, 1, 1}, QString())));
    }

    // The view

    void storesWhatTheViewChanges()
    {
        PlainFactory factory;
        LayoutView view(&factory);
        view.setTree(tree());
        editor->attach(&view, work);
        emit view.treeEdited(layout::setCurrentTab(tree(), {1}, 1));
        QCOMPARE(node({1}).current, 1);

        view.setTree(tree());
        emit view.tabAddRequested({1});
        QCOMPARE(node({1}).children.size(), std::size_t(3));
        QCOMPARE(node({1}).current, 2);
    }

    void cellMenu()
    {
        PlainFactory factory;
        LayoutView view(&factory);
        view.setTree(tree());
        bool maximized = false;
        editor->attach(&view, work,
                       {[&](QWidget *cell) { maximized = cell == view.cellAt({0}); },
                        [&](QWidget * /*cell*/) { return maximized; },
                        {}});

        // Locked: what leaves the layout alone.
        QCOMPARE(cellMenuTexts(view, {0}), QStringList{"Maximize"});
        choose(view, "Maximize");
        QTRY_VERIFY(maximized);
        QCOMPARE(cellMenuTexts(view, {0}), QStringList{"Restore"});
        // An empty cell has nothing then.
        QCOMPARE(cellMenuTexts(view, {1, 1, 1}), QStringList());

        view.setEditMode(true);
        QCOMPARE(
            cellMenuTexts(view, {1, 1, 1}),
            (QStringList{"Split Right", "Split Down", "Wrap in Tabs", "Add Tab", "Remove Cell"}));
        choose(view, "Remove Cell");
        QTRY_COMPARE(panel({1, 1}), QStringLiteral("c"));

        // Removing a panel asks first.
        int asked = 0;
        bool answer = false;
        editor->setConfirm([&](QWidget *, const QString &) {
            ++asked;
            return answer;
        });
        view.setTree(tree());
        QVERIFY(cellMenuTexts(view, {0}).contains("Duplicate Panel"));
        choose(view, "Clear Cell...");
        QTRY_COMPARE(asked, 1);
        QCOMPARE(panel({0}), QStringLiteral("a"));
        answer = true;
        cellMenuTexts(view, {0});
        choose(view, "Clear Cell...");
        QTRY_VERIFY(!node({0}).panel);
    }

    void tabMenu()
    {
        PlainFactory factory;
        LayoutView view(&factory);
        view.setTree(tree());
        editor->attach(&view, work);
        emit view.tabMenuRequested({1}, -1, QPoint());
        QVERIFY(!openMenu(view)); // the empty part of the bar

        // Locked: what leaves the layout alone.
        const auto count = [&] {
            for (const QAction *action : openMenu(view)->actions()) {
                if (action->text() == "Show Session Count")
                    return action->isChecked();
            }
            return false;
        };
        emit view.tabMenuRequested({1}, 0, QPoint());
        QCOMPARE(texts(openMenu(view)), QStringList{"Show Session Count"});
        QVERIFY(!count());
        choose(view, "Show Session Count");
        QTRY_VERIFY(layout::isTabCounted(node({1}), 0));
        emit view.tabMenuRequested({1}, 0, QPoint());
        QVERIFY(count());
        choose(view, "Show Session Count");
        QTRY_VERIFY(!layout::isTabCounted(node({1}), 0));

        view.setEditMode(true);
        emit view.tabMenuRequested({1}, 0, QPoint());
        QCOMPARE(texts(openMenu(view)),
                 (QStringList{"Add Tab", "Rename Tab...", "Show Session Count", "Move Left",
                              "Move Right", "Delete Tab..."}));
        choose(view, "Move Right");
        QTRY_COMPARE(node({1}).titles, (std::vector<QString>{"Both", "Second"}));
    }

private:
    LayoutNode tree() const { return *store->layout(work); }
    LayoutNode node(const NodePath &path) const
    {
        const LayoutNode *found = layout::nodeAt(*store->layout(work), path);
        return found ? *found : LayoutNode();
    }
    QString panel(const NodePath &path) const
    {
        const LayoutNode found = node(path);
        return found.panel ? found.panel->id : QString();
    }

    static QMenu *openMenu(const LayoutView &view)
    {
        for (QMenu *menu : view.findChildren<QMenu *>("layoutMenu")) {
            if (menu->isVisible())
                return menu;
        }
        return nullptr;
    }
    static QStringList texts(const QMenu *menu)
    {
        QStringList result;
        if (!menu)
            return result;
        for (const QAction *action : menu->actions()) {
            if (!action->isSeparator())
                result << action->text();
        }
        return result;
    }
    static QStringList cellMenuTexts(LayoutView &view, const NodePath &path)
    {
        if (QMenu *old = openMenu(view))
            old->close();
        emit view.cellMenuRequested(path, QPoint());
        return texts(openMenu(view));
    }
    static void choose(const LayoutView &view, const QString &text)
    {
        QMenu *menu = openMenu(view);
        QVERIFY(menu);
        for (QAction *action : menu->actions()) {
            if (action->text() == text) {
                action->trigger();
                menu->close();
                return;
            }
        }
        QFAIL(qPrintable("no command " + text));
    }

    std::unique_ptr<QTemporaryDir> folder;
    std::unique_ptr<PanelRegistry> registry;
    std::unique_ptr<DashboardStore> store;
    std::unique_ptr<LayoutEditor> editor;
    QString work;
    QString other;
};

QTEST_MAIN(LayoutEditorTest)
#include "tst_layouteditor.moc"
