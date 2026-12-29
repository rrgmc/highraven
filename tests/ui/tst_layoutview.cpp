// Copied from tests/layout/tst_layout_view.cpp of mirante-core
// (https://github.com/rrgmc/mirante-core), and adapted. Copyright (c) 2026 Rangel Reale, MIT
// license: licenses/mirante-core.txt LayoutView on hand-made trees with a fake CellFactory:
// building, the cell pool on updates, size and tab reports, detaching; and the CellFrame.
#include "support/VirtualTime.h"
#include "support/Wait.h"
#include "ui/layout/CellFactory.h"
#include "ui/layout/CellFrame.h"
#include "ui/layout/HeaderPill.h"
#include "ui/layout/LayoutView.h"
#include "ui/layout/TabCount.h"
#include "ui/style/Icons.h"

#include <QApplication>
#include <QCursor>
#include <QEnterEvent>
#include <QKeySequence>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPointer>
#include <QSignalSpy>
#include <QSplitter>
#include <QTabBar>
#include <QTabWidget>
#include <QToolButton>

#include <memory>
#include <utility>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;

namespace
{

Panel itemRef(const QString &item)
{
    return Panel{item, QStringLiteral("test"), QString(), {}, {}};
}

LayoutNode cell(const QString &item)
{
    LayoutNode node;
    node.panel = itemRef(item);
    return node;
}

LayoutNode split(Qt::Orientation dir, std::vector<LayoutNode> children,
                 std::vector<double> sizes = {})
{
    LayoutNode node;
    node.kind = LayoutNode::Kind::Split;
    node.dir = dir;
    node.sizes = sizes.empty() ? std::vector<double>(children.size(), 1.0) : std::move(sizes);
    node.children = std::move(children);
    return node;
}

LayoutNode tabs(std::vector<LayoutNode> children, int current = 0)
{
    LayoutNode node;
    node.kind = LayoutNode::Kind::Tabs;
    for (std::size_t i = 0; i < children.size(); ++i)
        node.titles.push_back(QStringLiteral("Tab %1").arg(i + 1));
    node.children = std::move(children);
    node.current = current;
    return node;
}

// a | (b over tabs[c, d])
LayoutNode sampleTree()
{
    return split(
        Qt::Horizontal,
        {cell(QStringLiteral("a")),
         split(Qt::Vertical, {cell(QStringLiteral("b")),
                              tabs({cell(QStringLiteral("c")), cell(QStringLiteral("d"))})})});
}

// Makes a QLabel named after the item, or a CellFrame when frames is set.
class FakeFactory : public CellFactory
{
public:
    QWidget *createCell(const std::optional<Panel> &panel, QWidget *parent) override
    {
        ++created;
        if (frames) {
            auto *frame = new CellFrame(parent);
            frame->setTitle(panel ? panel->id.toUpper() : QString());
            return frame;
        }
        auto *label = new QLabel(panel ? panel->id : QStringLiteral("empty"), parent);
        label->setObjectName(panel ? panel->id : QStringLiteral("empty"));
        return label;
    }

    void updateCell(QWidget *cell, const Panel &panel) override
    {
        updated << panel.id;
        cell->setProperty("title", panel.title);
    }

    int created = 0;
    QStringList updated;
    bool frames = false;
};

QToolButton *toolButton(const QWidget *frame, const QString &toolTipStart)
{
    for (QToolButton *button : frame->findChildren<QToolButton *>()) {
        if (button->toolTip().startsWith(toolTipStart))
            return button;
    }
    return nullptr;
}

} // namespace

class TestLayoutView : public QObject
{
    Q_OBJECT

public:
    static void initMain() { VirtualTime::installForGui(); }

private slots:
    void buildsWidgets();
    void sizesOnlyKeepsWidgets();
    void settingsChangeKeepsWidgets();
    void tabsShowCounts();
    void countsOnlyInSight();
    void structuralChangeReusesCells();
    void equalRefsKeepOrder();
    void leftoverCellsAreDestroyed();
    void splitterMoveReportsAfterDelay();
    void tabChangeReportsAtOnce();
    void addTabButtonInEditMode();
    void tabBarDragsInEditMode();
    void tabsMoveInEditMode();
    void movedTabKeepsPathsInStep();
    void cellSignalsCarryPath();
    void editModeReachesFrames();
    void detachAndReattach();
    void frameBody();
    void frameHeaderWidget();
    void hiddenHeader();
    void maximizeButton();

private:
    VirtualTime &m_time = VirtualTime::get();
};

void TestLayoutView::buildsWidgets()
{
    FakeFactory factory;
    LayoutView view(&factory);
    view.setTree(sampleTree());

    QWidget *a = view.cellAt({0});
    QWidget *b = view.cellAt({1, 0});
    QWidget *c = view.cellAt({1, 1, 0});
    QWidget *d = view.cellAt({1, 1, 1});
    QVERIFY(a && b && c && d);
    QCOMPARE(a->objectName(), QStringLiteral("a"));
    QCOMPARE(d->objectName(), QStringLiteral("d"));
    QVERIFY(qobject_cast<QSplitter *>(a->parentWidget()));
    QVERIFY(view.cellAt({1}) == nullptr); // a split, not a cell

    QCOMPARE(view.pathOf(c), std::optional<NodePath>(NodePath{1, 1, 0}));
    QVERIFY(!view.pathOf(&view));

    const std::vector<QWidget *> visible = view.visibleCells();
    QCOMPARE(visible, (std::vector<QWidget *>{a, b, c}));
}

void TestLayoutView::sizesOnlyKeepsWidgets()
{
    FakeFactory factory;
    LayoutView view(&factory);
    view.resize(800, 600);
    view.show();
    QVERIFY(testing::waitForWindowExposed(&view));
    view.setTree(sampleTree());
    QSignalSpy edited(&view, &LayoutView::treeEdited);

    QWidget *a = view.cellAt({0});
    QWidget *c = view.cellAt({1, 1, 0});
    QWidget *d = view.cellAt({1, 1, 1});
    auto *outer = qobject_cast<QSplitter *>(a->parentWidget());
    const int created = factory.created;

    LayoutNode tree = sampleTree();
    tree.sizes = {1.0, 3.0};
    tree.children[1].children[1].current = 1;
    view.setTree(tree);

    QCOMPARE(factory.created, created);
    QCOMPARE(view.cellAt({0}), a);
    QCOMPARE(view.cellAt({1, 1, 0}), c);
    QCOMPARE(view.cellAt({1, 1, 1}), d);
    QCOMPARE(a->parentWidget(), outer);

    QTRY_VERIFY(outer->sizes()[1] > 2 * outer->sizes()[0]);

    auto *tabWidget = d->parentWidget()->parentWidget();
    QCOMPARE(qobject_cast<QTabWidget *>(tabWidget)->currentIndex(), 1);
    QCOMPARE(view.visibleCells(), (std::vector<QWidget *>{a, view.cellAt({1, 0}), d}));

    m_time.advance(400ms);
    QCOMPARE(edited.count(), 0);
}

void TestLayoutView::structuralChangeReusesCells()
{
    FakeFactory factory;
    LayoutView view(&factory);
    view.setTree(sampleTree());
    QWidget *a = view.cellAt({0});
    QWidget *b = view.cellAt({1, 0});
    QWidget *c = view.cellAt({1, 1, 0});
    QWidget *d = view.cellAt({1, 1, 1});
    QPointer<QWidget> outer = a->parentWidget();

    // Split a: a new cell e appears to its right.
    const EditResult result =
        layout::splitCell(sampleTree(), {0}, Edge::Right, itemRef(QStringLiteral("e")));
    const int created = factory.created;
    view.setTree(result.tree);
    QCOMPARE(factory.created, created + 1);
    QCOMPARE(view.cellAt({0, 0}), a);
    QCOMPARE(view.cellAt({0, 1})->objectName(), QStringLiteral("e"));
    QCOMPARE(view.cellAt({1, 0}), b);
    QCOMPARE(view.cellAt({1, 1, 0}), c);
    QCOMPARE(view.cellAt({1, 1, 1}), d);
    QVERIFY(outer.isNull());

    // Move d to the left of a.
    const EditResult moved = layout::moveNode(result.tree, {1, 1, 1}, {0, 0},
                                              DropZone{DropZone::Kind::Edge, Edge::Left, 0});
    view.setTree(moved.tree);
    QCOMPARE(factory.created, created + 1);
    for (QWidget *widget : {a, b, c, d})
        QVERIFY(view.pathOf(widget).has_value());
    QCOMPARE(view.cellAt(moved.path), d);
}

void TestLayoutView::equalRefsKeepOrder()
{
    FakeFactory factory;
    LayoutView view(&factory);
    view.setTree(split(Qt::Horizontal, {cell(QStringLiteral("x")), cell(QStringLiteral("x"))}));
    QWidget *first = view.cellAt({0});
    QWidget *second = view.cellAt({1});
    QVERIFY(first != second);

    // Nest the pair one level deeper: both widgets stay, in the same order.
    view.setTree(split(Qt::Vertical, {split(Qt::Horizontal,
                                            {cell(QStringLiteral("x")), cell(QStringLiteral("x"))}),
                                      cell(QStringLiteral("y"))}));
    QCOMPARE(view.cellAt({0, 0}), first);
    QCOMPARE(view.cellAt({0, 1}), second);
}

void TestLayoutView::leftoverCellsAreDestroyed()
{
    FakeFactory factory;
    LayoutView view(&factory);
    view.setTree(sampleTree());
    QPointer<QWidget> a = view.cellAt({0});
    QWidget *b = view.cellAt({1, 0});

    view.setTree(layout::removeNode(sampleTree(), {0}));
    QVERIFY(a.isNull());
    QVERIFY(view.pathOf(b).has_value());
}

void TestLayoutView::splitterMoveReportsAfterDelay()
{
    FakeFactory factory;
    LayoutView view(&factory);
    view.resize(800, 600);
    view.show();
    QVERIFY(testing::waitForWindowExposed(&view));
    view.setTree(sampleTree());
    QSignalSpy edited(&view, &LayoutView::treeEdited);

    auto *outer = qobject_cast<QSplitter *>(view.cellAt({0})->parentWidget());
    QTRY_VERIFY(outer->width() > 0);
    const QList<int> before = outer->sizes();
    const int total = before[0] + before[1];
    outer->setSizes({total / 4, total - total / 4});
    emit outer->splitterMoved(total / 4, 1);
    QCOMPARE(edited.count(), 0);

    m_time.advance(299ms);
    QCOMPARE(edited.count(), 0);
    m_time.advance(1ms);
    QCOMPARE(edited.count(), 1);
    const auto tree = edited.at(0).at(0).value<LayoutNode>();
    QCOMPARE(tree.sizes.size(), std::size_t(2));
    QVERIFY(qAbs(tree.sizes[0] - 0.25) < 0.02);
    QVERIFY(qAbs(tree.sizes[1] - 0.75) < 0.02);
    QCOMPARE(view.tree().sizes, tree.sizes);

    // The owner passes the tree back: nothing is rebuilt or reported.
    QWidget *a = view.cellAt({0});
    view.setTree(tree);
    QCOMPARE(view.cellAt({0}), a);
    m_time.advance(400ms);
    QCOMPARE(edited.count(), 1);
}

// In edit mode, dragging a tab out of its bar drags that tab's content, and
// dragging the empty part of the tab bar drags the whole tab group.
void TestLayoutView::tabBarDragsInEditMode()
{
    FakeFactory factory;
    LayoutView view(&factory);
    view.resize(800, 600);
    view.setTree(sampleTree());
    view.show();
    QVERIFY(testing::waitForWindowExposed(&view));
    auto *tabWidget =
        qobject_cast<QTabWidget *>(view.cellAt({1, 1, 0})->parentWidget()->parentWidget());
    QVERIFY(tabWidget);
    QTabBar *bar = tabWidget->tabBar();
    QSignalSpy started(&view, &LayoutView::cellDragStarted);
    const auto drag = [bar](const QPoint &from, const QPoint &by) {
        QTest::mousePress(bar, Qt::LeftButton, {}, from);
        QMouseEvent move(QEvent::MouseMove, QPointF(from + by),
                         bar->mapToGlobal(QPointF(from + by)), Qt::NoButton, Qt::LeftButton,
                         Qt::NoModifier);
        QApplication::sendEvent(bar, &move);
        QTest::mouseRelease(bar, Qt::LeftButton, {}, from + by);
    };
    const QPoint out(0, bar->height());
    const QPoint along(40, 0);
    const QPoint onTab = bar->tabRect(1).center();
    const QPoint empty(bar->tabRect(bar->count() - 1).right() + 30, bar->height() / 2);

    // Locked: no drag.
    drag(onTab, out);
    QCOMPARE(started.count(), 0);

    view.setEditMode(true);
    // Within the bar a tab does not start a drag.
    drag(onTab, QPoint(4, 0));
    QCOMPARE(started.count(), 0);
    drag(onTab, out);
    QCOMPARE(started.count(), 1);
    QCOMPARE(started.at(0).at(0).value<NodePath>(), (NodePath{1, 1, 1}));
    QVERIFY(bar->width() > empty.x());
    drag(empty, along);
    QCOMPARE(started.count(), 2);
    QCOMPARE(started.at(1).at(0).value<NodePath>(), (NodePath{1, 1}));
    QCOMPARE(view.widgetAt({1, 1}), static_cast<QWidget *>(tabWidget));

    // Hovering shows the open hand in edit mode only.
    const auto hover = [bar](const QPoint &at) {
        QMouseEvent move(QEvent::MouseMove, QPointF(at), bar->mapToGlobal(QPointF(at)),
                         Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(bar, &move);
    };
    hover(empty);
    QCOMPARE(bar->cursor().shape(), Qt::OpenHandCursor);
    view.setEditMode(false);
    hover(onTab);
    QCOMPARE(bar->cursor().shape(), Qt::ArrowCursor);
}

// In edit mode, a tab dragged along its bar moves in the tree. Its cell is not
// made again, and a drag out of the bar then names its new place. Locked, the
// tabs stay.
void TestLayoutView::tabsMoveInEditMode()
{
    FakeFactory factory;
    LayoutView view(&factory);
    view.resize(800, 600);
    view.setTree(sampleTree());
    view.show();
    QVERIFY(testing::waitForWindowExposed(&view));
    QWidget *c = view.cellAt({1, 1, 0});
    QWidget *d = view.cellAt({1, 1, 1});
    auto *tabWidget = qobject_cast<QTabWidget *>(c->parentWidget()->parentWidget());
    QVERIFY(tabWidget);
    QTabBar *bar = tabWidget->tabBar();
    const auto dragAlong = [bar] {
        const QPoint from = bar->tabRect(0).center();
        const int end = bar->tabRect(bar->count() - 1).right();
        QTest::mousePress(bar, Qt::LeftButton, {}, from);
        QPoint at = from;
        while (at.x() < end) {
            at.rx() += 8;
            QMouseEvent move(QEvent::MouseMove, QPointF(at), bar->mapToGlobal(QPointF(at)),
                             Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(bar, &move);
        }
        QTest::mouseRelease(bar, Qt::LeftButton, {}, at);
    };

    // Locked: the tabs stay.
    QVERIFY(!bar->isMovable());
    dragAlong();
    QCOMPARE(view.cellAt({1, 1, 0}), c);

    view.setEditMode(true);
    QVERIFY(bar->isMovable());
    const int created = factory.created;
    QSignalSpy edited(&view, &LayoutView::treeEdited);
    QSignalSpy started(&view, &LayoutView::cellDragStarted);
    dragAlong();
    QCOMPARE(started.count(), 0);
    QVERIFY(edited.count() > 0);
    const auto tree = edited.last().at(0).value<LayoutNode>();
    QCOMPARE(layout::nodeAt(tree, {1, 1, 0})->panel->id, QStringLiteral("d"));
    QCOMPARE(layout::nodeAt(tree, {1, 1, 1})->panel->id, QStringLiteral("c"));
    QCOMPARE(layout::nodeAt(tree, {1, 1})->current, bar->currentIndex());
    QCOMPARE(view.cellAt({1, 1, 0}), d);
    QCOMPARE(view.cellAt({1, 1, 1}), c);
    QCOMPARE(view.pathOf(c), std::optional<NodePath>(NodePath{1, 1, 1}));
    QCOMPARE(tabWidget->indexOf(c), 1);
    QCOMPARE(tabWidget->currentWidget(), c);
    QCOMPARE(view.visibleCells().back(), c);
    QCOMPARE(factory.created, created);

    // The tree coming back from the model changes nothing.
    view.setTree(tree);
    QCOMPARE(view.widgetAt({1, 1}), static_cast<QWidget *>(tabWidget));
    QCOMPARE(view.cellAt({1, 1, 1}), c);
    QCOMPARE(tabWidget->indexOf(c), 1);

    // A drag out of the bar names the new place, and leaves no bar drag behind.
    const QPoint from = bar->tabRect(1).center();
    const QPoint to = from + QPoint(0, bar->height());
    QTest::mousePress(bar, Qt::LeftButton, {}, from);
    QMouseEvent move(QEvent::MouseMove, QPointF(to), bar->mapToGlobal(QPointF(to)), Qt::NoButton,
                     Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(bar, &move);
    QCOMPARE(started.count(), 1);
    QCOMPARE(started.at(0).at(0).value<NodePath>(), (NodePath{1, 1, 1}));
    QTest::mouseRelease(bar, Qt::LeftButton, {}, to);
    dragAlong();
    QCOMPARE(view.cellAt({1, 1, 0}), c);
}

// A move changes the paths of what is inside the moved tabs too.
void TestLayoutView::movedTabKeepsPathsInStep()
{
    FakeFactory factory;
    LayoutView view(&factory);
    view.resize(800, 600);
    view.setTree(tabs({split(Qt::Vertical, {cell(QStringLiteral("a")), cell(QStringLiteral("b"))}),
                       cell(QStringLiteral("c")), cell(QStringLiteral("d"))}));
    view.setEditMode(true);
    view.show();
    QVERIFY(testing::waitForWindowExposed(&view));
    auto *tabWidget = qobject_cast<QTabWidget *>(view.widgetAt({}));
    QVERIFY(tabWidget);
    QWidget *a = view.cellAt({0, 0});
    QWidget *c = view.cellAt({1});
    auto *inner = qobject_cast<QSplitter *>(view.widgetAt({0}));
    QVERIFY(inner);

    tabWidget->tabBar()->moveTab(0, 2);
    QCOMPARE(view.cellAt({2, 0}), a);
    QCOMPARE(view.cellAt({0}), c);
    QCOMPARE(view.widgetAt({2}), static_cast<QWidget *>(inner));
    QCOMPARE(view.tree().children.at(2).kind, LayoutNode::Kind::Split);
    QCOMPARE(view.tree().current, 2);

    // A size reported later reaches the split at its new place.
    QSignalSpy edited(&view, &LayoutView::treeEdited);
    tabWidget->setCurrentIndex(2);
    const QList<int> before = inner->sizes();
    const int total = before[0] + before[1];
    inner->setSizes({total / 4, total - total / 4});
    emit inner->splitterMoved(total / 4, 1);
    m_time.advance(300ms);
    QCOMPARE(edited.count(), 1);
    const auto tree = edited.last().at(0).value<LayoutNode>();
    QVERIFY(qAbs(layout::nodeAt(tree, {2})->sizes[0] - 0.25) < 0.02);
}

// A tab group's + button shows only in edit mode, and reports the group's path.
void TestLayoutView::addTabButtonInEditMode()
{
    FakeFactory factory;
    LayoutView view(&factory);
    view.setTree(sampleTree());
    auto *tabWidget =
        qobject_cast<QTabWidget *>(view.cellAt({1, 1, 0})->parentWidget()->parentWidget());
    QVERIFY(tabWidget);
    auto *add = tabWidget->findChild<QToolButton *>(QStringLiteral("addTabButton"));
    QVERIFY(add);
    QVERIFY(add->isHidden());

    view.setEditMode(true);
    QVERIFY(!add->isHidden());
    // It sits just after the last tab.
    QTabBar *bar = tabWidget->tabBar();
    const QRect last = bar->tabRect(bar->count() - 1);
    QCOMPARE(add->geometry().left(), bar->mapTo(tabWidget, last.topRight()).x() + 2);
    QSignalSpy requested(&view, &LayoutView::tabAddRequested);
    add->click();
    QCOMPARE(requested.count(), 1);
    QCOMPARE(requested.at(0).at(0).value<NodePath>(), (NodePath{1, 1}));

    view.setEditMode(false);
    QVERIFY(add->isHidden());
}

void TestLayoutView::tabChangeReportsAtOnce()
{
    FakeFactory factory;
    LayoutView view(&factory);
    view.setTree(sampleTree());
    QSignalSpy edited(&view, &LayoutView::treeEdited);

    auto *tabWidget =
        qobject_cast<QTabWidget *>(view.cellAt({1, 1, 0})->parentWidget()->parentWidget());
    QVERIFY(tabWidget);
    tabWidget->setCurrentIndex(1);
    QCOMPARE(edited.count(), 1);
    const auto tree = edited.at(0).at(0).value<LayoutNode>();
    QCOMPARE(layout::nodeAt(tree, {1, 1})->current, 1);
    QCOMPARE(view.visibleCells().back(), view.cellAt({1, 1, 1}));
}

void TestLayoutView::cellSignalsCarryPath()
{
    FakeFactory factory;
    factory.frames = true;
    LayoutView view(&factory);
    view.setTree(sampleTree());
    QSignalSpy menu(&view, &LayoutView::cellMenuRequested);
    QSignalSpy drag(&view, &LayoutView::cellDragStarted);

    auto *frame = qobject_cast<CellFrame *>(view.cellAt({1, 0}));
    QVERIFY(frame);
    emit frame->menuRequested(QPoint(5, 6));
    QCOMPARE(menu.count(), 1);
    QCOMPARE(menu.at(0).at(0).value<NodePath>(), (NodePath{1, 0}));
    QCOMPARE(menu.at(0).at(1).toPoint(), QPoint(5, 6));

    // After a rebuild the same frame reports its new path.
    view.setTree(layout::wrapInTabs(sampleTree(), {}, QStringLiteral("All")).tree);
    QCOMPARE(view.cellAt({0, 1, 0}), frame);
    emit frame->dragStarted();
    QCOMPARE(drag.count(), 1);
    QCOMPARE(drag.at(0).at(0).value<NodePath>(), (NodePath{0, 1, 0}));
}

void TestLayoutView::editModeReachesFrames()
{
    FakeFactory factory;
    factory.frames = true;
    LayoutView view(&factory);
    view.setTree(sampleTree());
    view.setEditMode(true);
    QVERIFY(view.editMode());

    // A frame made after the change starts in edit mode too.
    view.setTree(
        layout::splitCell(sampleTree(), {0}, Edge::Right, itemRef(QStringLiteral("e"))).tree);
    auto *frame = qobject_cast<CellFrame *>(view.cellAt({0, 1}));
    QVERIFY(frame);
    QSignalSpy drag(frame, &CellFrame::dragStarted);

    QWidget *header =
        frame->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly).value(0);
    QVERIFY(header);
    QCOMPARE(header->cursor().shape(), Qt::OpenHandCursor);
    view.resize(600, 400);
    view.show();
    QVERIFY(testing::waitForWindowExposed(&view));
    QTest::mousePress(header, Qt::LeftButton, {}, QPoint(10, 5));
    QMouseEvent move(QEvent::MouseMove, QPointF(60, 5), header->mapToGlobal(QPointF(60, 5)),
                     Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(header, &move);
    QCOMPARE(drag.count(), 1);
    QTest::mouseRelease(header, Qt::LeftButton, {}, QPoint(60, 5));

    view.setEditMode(false);
    QCOMPARE(header->cursor().shape(), Qt::ArrowCursor);
}

void TestLayoutView::detachAndReattach()
{
    FakeFactory factory;
    LayoutView view(&factory);
    view.resize(800, 600);
    view.show();
    view.setTree(sampleTree());
    QWidget *a = view.cellAt({0});
    QWidget *c = view.cellAt({1, 1, 0});
    auto *outer = qobject_cast<QSplitter *>(a->parentWidget());
    auto *tabWidget = qobject_cast<QTabWidget *>(c->parentWidget()->parentWidget());

    QCOMPARE(view.detachCell({0}), a);
    QVERIFY(outer->widget(0) != a);
    QVERIFY(a->parentWidget() != outer);
    QCOMPARE(view.cellAt({0}), a);
    QCOMPARE(view.detachCell({1, 1, 0}), c);
    QVERIFY(tabWidget->widget(0) != c);
    QCOMPARE(tabWidget->tabText(0), QStringLiteral("Tab 1"));

    // A sizes-only update keeps them detached.
    LayoutNode resized = sampleTree();
    resized.sizes = {3.0, 1.0};
    view.setTree(resized);
    QVERIFY(outer->widget(0) != a);

    view.reattachCell(a);
    QCOMPARE(outer->widget(0), a);
    QVERIFY(a->isVisible());
    view.reattachCell(c);
    QCOMPARE(tabWidget->widget(0), c);
    QCOMPARE(tabWidget->currentIndex(), 0);

    // A detached cell stays detached across a rebuild, then goes back to its new place.
    view.detachCell({0});
    const EditResult result = layout::splitCell(sampleTree(), {0}, Edge::Bottom, std::nullopt);
    view.setTree(result.tree);
    QCOMPARE(view.cellAt({0, 0}), a);
    auto *inner = qobject_cast<QSplitter *>(view.cellAt({0, 1})->parentWidget());
    QVERIFY(inner && inner->widget(0) != a);
    view.reattachCell(a);
    QCOMPARE(inner->widget(0), a);
}

void TestLayoutView::frameBody()
{
    CellFrame frame;
    frame.setTitle(QStringLiteral("Item"));
    auto *body = new QLabel(QStringLiteral("the body"));
    frame.setBody(body);
    QCOMPARE(frame.body(), body);
    QVERIFY(frame.isAncestorOf(body));

    frame.resize(300, 200);
    frame.show();
    QVERIFY(body->isVisible());

    // A title the panel was not given stands after the type. A name the user gave takes the place
    // of the type's, in the same pill.
    const auto *name = frame.findChild<HeaderPill *>(QStringLiteral("cellTitle"));
    const auto *type = frame.findChild<HeaderPill *>(QStringLiteral("cellType"));
    QVERIFY(name && type);
    const QIcon icon = icons::icon(icons::Icon::Project);
    frame.setType(QStringLiteral("hours"), QStringLiteral("Hours"), icon);
    QCOMPARE(type->text(), QStringLiteral("Hours"));
    QCOMPARE(name->text(), QStringLiteral("Item"));
    const QColor fill = type->fillColor(frame.palette());
    frame.setTitle(QStringLiteral("My name"), true);
    QCOMPARE(type->text(), QStringLiteral("My name"));
    QVERIFY(type->toolTip().contains(QStringLiteral("Hours")));
    QCOMPARE(type->fillColor(frame.palette()), fill);
    QVERIFY(!type->icon().isNull());
    QVERIFY(name->isBlank());
    QCOMPARE(frame.title(), QStringLiteral("My name"));
    frame.setTitle(QString(), true);
    QCOMPARE(type->text(), QStringLiteral("Hours"));
    frame.setTitle(QStringLiteral("Waiting"));
    QCOMPARE(type->text(), QStringLiteral("Hours"));
    QCOMPARE(name->text(), QStringLiteral("Waiting"));
}

void TestLayoutView::frameHeaderWidget()
{
    CellFrame frame;
    frame.setTitle(QStringLiteral("Item"));
    frame.setMaximizeButtonVisible(true);
    frame.setEditMode(true);
    frame.resize(500, 200);
    frame.show();
    QVERIFY(testing::waitForWindowExposed(&frame));

    auto toolbar = std::make_unique<QLabel>(QStringLiteral("toolbar"));
    frame.setHeaderWidget(toolbar.get());
    QVERIFY(frame.isAncestorOf(toolbar.get()));
    QVERIFY(toolbar->isVisible());

    // Between the name and the menu button, which comes before the maximize button.
    QWidget *name = frame.findChild<QWidget *>(QStringLiteral("cellTitle"));
    QToolButton *menu = toolButton(&frame, QStringLiteral("Panel menu"));
    QToolButton *maximize = frame.findChild<QToolButton *>(QStringLiteral("maximizeButton"));
    QVERIFY(name && menu && maximize);
    QTRY_VERIFY(toolbar->width() > 0);
    const auto x = [&frame](const QWidget *widget) {
        return widget->mapTo(&frame, QPoint(0, 0)).x();
    };
    QVERIFY(x(name) < x(toolbar.get()));
    QVERIFY(x(toolbar.get()) < x(menu));
    QVERIFY(x(menu) < x(maximize));

    // Removing it leaves it to its owner.
    frame.setHeaderWidget(nullptr);
    QVERIFY(!frame.isAncestorOf(toolbar.get()));
    QVERIFY(!toolbar->isVisible());

    // Deleted by its owner while in the header, it simply goes.
    auto *other = new QLabel(QStringLiteral("other"));
    frame.setHeaderWidget(other);
    delete other;
    frame.setHeaderWidget(toolbar.get());
    QVERIFY(frame.isAncestorOf(toolbar.get()));
    frame.setHeaderWidget(nullptr);
}

// The body has the whole cell, and the header comes over it when the mouse rests at the top edge.
void TestLayoutView::hiddenHeader()
{
    CellFrame frame;
    frame.setType(QStringLiteral("hours"), QStringLiteral("Hours"), QIcon());
    auto *body = new QWidget;
    frame.setBody(body);
    frame.setMaximizeButtonVisible(true);
    frame.resize(400, 200);
    frame.show();
    QVERIFY(testing::waitForWindowExposed(&frame));
    auto *header = frame.findChild<QWidget *>(QStringLiteral("cellHeader"));
    auto *edge = frame.findChild<QWidget *>(QStringLiteral("headerEdge"));
    QVERIFY(header && edge);
    QVERIFY(header->isVisible() && !edge->isVisible());
    const int headerHeight = header->height();
    const int bodyHeight = body->height();

    // Qt tells what is under the pointer whenever something shows or closes.
    QCursor::setPos(frame.mapToGlobal(QPoint(200, 150)));
    frame.setHeaderHidden(true);
    QVERIFY(!header->isVisible() && edge->isVisible());
    QTRY_COMPARE(body->height(), bodyHeight + headerHeight);

    const auto enter = [](QWidget *widget) {
        QEnterEvent event(QPointF(5, 2), QPointF(5, 2), QPointF(5, 2));
        QApplication::sendEvent(widget, &event);
    };
    const auto leave = [](QWidget *widget) {
        QEvent event(QEvent::Leave);
        QApplication::sendEvent(widget, &event);
    };
    // Going by does not show it.
    enter(edge);
    m_time.advance(100ms);
    leave(edge);
    m_time.advance(1s);
    QVERIFY(!header->isVisible());

    // Resting there does. The body keeps its place under it.
    enter(edge);
    m_time.advance(300ms);
    QVERIFY(header->isVisible());
    QCOMPARE(header->geometry(), QRect(2, 2, 396, headerHeight));
    QCOMPARE(body->height(), bodyHeight + headerHeight);
    // It stays while the mouse is on it, and its buttons work.
    leave(edge);
    enter(header);
    m_time.advance(5s);
    QVERIFY(header->isVisible());
    QSignalSpy requested(&frame, &CellFrame::maximizeRequested);
    frame.findChild<QToolButton *>(QStringLiteral("maximizeButton"))->click();
    QCOMPARE(requested.count(), 1);

    // Also while a menu of it is open.
    QMenu menu(&frame);
    menu.addAction(QStringLiteral("One"));
    menu.popup(frame.mapToGlobal(QPoint(0, 50)));
    leave(header);
    m_time.advance(5s);
    QVERIFY(header->isVisible());
    menu.close();
    m_time.advance(1s);
    QVERIFY(!header->isVisible());

    // A click at the edge does not wait, and a new body goes under it too.
    frame.setBody(new QWidget);
    QTest::mousePress(edge, Qt::LeftButton);
    QVERIFY(header->isVisible());
    leave(edge);
    m_time.advance(1s);
    QVERIFY(!header->isVisible());

    // It has its place in edit mode and in a maximized cell.
    frame.setEditMode(true);
    QVERIFY(header->isVisible() && !edge->isVisible());
    frame.setMaximized(true);
    frame.setEditMode(false);
    QVERIFY(header->isVisible());
    frame.setMaximized(false);
    QVERIFY(!header->isVisible() && edge->isVisible());

    // Edit mode can leave it hidden. The one over the body is the handle then, and goes after the
    // drag.
    frame.setHeaderShownInEditMode(false);
    frame.setEditMode(true);
    QVERIFY(!header->isVisible() && edge->isVisible());
    enter(edge);
    m_time.advance(300ms);
    QVERIFY(header->isVisible());
    leave(edge);
    enter(header);
    QSignalSpy dragged(&frame, &CellFrame::dragStarted);
    QTest::mousePress(header, Qt::LeftButton, {}, QPoint(150, 5));
    QMouseEvent move(QEvent::MouseMove, QPointF(200, 60), header->mapToGlobal(QPointF(200, 60)),
                     Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(header, &move);
    QCOMPARE(dragged.count(), 1);
    m_time.advance(1s);
    QVERIFY(!header->isVisible());
    frame.setHeaderShownInEditMode(true);
    QVERIFY(header->isVisible() && !edge->isVisible());
    frame.setEditMode(false);
    QVERIFY(!header->isVisible() && edge->isVisible());

    frame.setHeaderHidden(false);
    QVERIFY(header->isVisible() && !edge->isVisible());
    QTRY_COMPARE(frame.body()->height(), bodyHeight);
}

void TestLayoutView::maximizeButton()
{
    CellFrame frame;
    frame.setTitle(QStringLiteral("Item"));
    auto *button = frame.findChild<QToolButton *>(QStringLiteral("maximizeButton"));
    QVERIFY(button);
    QVERIFY(!button->isVisibleTo(&frame));

    frame.setMaximizeButtonVisible(true);
    QVERIFY(button->isVisibleTo(&frame));
    const QString shortcut =
        QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_M).toString(QKeySequence::NativeText);
    QVERIFY(button->toolTip().startsWith(QStringLiteral("Maximize")));
    QVERIFY(button->toolTip().contains(shortcut));
    QVERIFY(!button->icon().isNull());

    QSignalSpy requested(&frame, &CellFrame::maximizeRequested);
    button->click();
    QCOMPARE(requested.count(), 1);

    frame.setMaximized(true);
    QVERIFY(button->toolTip().startsWith(QStringLiteral("Restore")));
    QVERIFY(button->toolTip().contains(shortcut));
    frame.setMaximized(false);
    QVERIFY(button->toolTip().startsWith(QStringLiteral("Maximize")));

    frame.setMaximizeButtonVisible(false);
    QVERIFY(!button->isVisibleTo(&frame));

    // A double click on the header does the same, while there is a button.
    auto *header = frame.findChild<QWidget *>(QStringLiteral("cellHeader"));
    QTest::mouseDClick(header, Qt::LeftButton);
    QCOMPARE(requested.count(), 1);
    frame.setMaximizeButtonVisible(true);
    QTest::mouseDClick(header, Qt::LeftButton);
    QCOMPARE(requested.count(), 2);
}

// A change of a panel's settings or title reaches its widget, and rebuilds nothing.
void TestLayoutView::settingsChangeKeepsWidgets()
{
    FakeFactory factory;
    LayoutView view(&factory);
    view.setTree(sampleTree());
    const int created = factory.created;
    QWidget *b = view.cellAt({1, 0});

    LayoutNode changed = sampleTree();
    changed.children[1].children[0].panel->settings.insert(QStringLiteral("project"),
                                                           QStringLiteral("demo"));
    changed.children[1].children[0].panel->title = QStringLiteral("Demo");
    view.setTree(changed);
    QCOMPARE(view.cellAt({1, 0}), b);
    QCOMPARE(factory.created, created);
    QCOMPARE(factory.updated, QStringList{QStringLiteral("b")});
    QCOMPARE(b->property("title").toString(), QStringLiteral("Demo"));

    // The same together with an edit that moves the cell.
    changed.children[1].children[0].panel->title = QStringLiteral("Again");
    view.setTree(layout::wrapInTabs(changed, {}, QStringLiteral("All")).tree);
    QCOMPARE(view.cellAt({0, 1, 0}), b);
    QCOMPARE(factory.created, created);
    QCOMPARE(b->property("title").toString(), QStringLiteral("Again"));
}

// A tab that is to show it has the number of the first list in it.
void TestLayoutView::tabsShowCounts()
{
    FakeFactory factory;
    factory.frames = true;
    LayoutView view(&factory);
    // tabs[ c, h[ d, e ] ]
    LayoutNode tree = tabs({cell("c"), split(Qt::Horizontal, {cell("d"), cell("e")})});
    view.setTree(tree);
    view.resize(600, 300);
    view.show();
    QVERIFY(waitForWindowExposed(&view));
    const QTabBar *bar = qobject_cast<QTabWidget *>(view.widgetAt({}))->tabBar();
    const auto frameAt = [&](const NodePath &path) {
        return qobject_cast<CellFrame *>(view.cellAt(path));
    };
    frameAt({0})->setItemCount(4);
    frameAt({1, 1})->setItemCount(12);
    QCOMPARE(TabCount::at(bar, 0), 0); // not asked for
    const int width = bar->tabRect(1).width();

    tree = layout::setTabCounted(tree, {}, 1, true);
    view.setTree(tree);
    QCOMPARE(TabCount::at(bar, 0), 0);
    QCOMPARE(TabCount::at(bar, 1), 12); // the first cell has no list
    QVERIFY(bar->tabRect(1).width() > width);
    const QWidget *pill = bar->tabButton(1, QTabBar::RightSide);
    QVERIFY(pill->isVisible());
    QVERIFY(bar->tabRect(1).contains(pill->geometry()));
    QCOMPARE(pill->size(), pill->sizeHint());

    frameAt({1, 1})->setItemCount(7);
    QCOMPARE(TabCount::at(bar, 1), 7);
    frameAt({1, 1})->setItemCount(0);
    QCOMPARE(TabCount::at(bar, 1), 0);
    QCOMPARE(bar->tabRect(1).width(), width);
    frameAt({1, 1})->setItemCount(std::nullopt); // no list any more
    QCOMPARE(TabCount::at(bar, 1), 0);
    frameAt({1, 0})->setItemCount(3);
    QCOMPARE(TabCount::at(bar, 1), 3);

    // It goes with its tab, and stays when the cell is taken out to be maximized.
    view.setTree(layout::moveTab(tree, {}, 1, 0));
    bar = qobject_cast<QTabWidget *>(view.widgetAt({}))->tabBar();
    QCOMPARE(TabCount::at(bar, 0), 3);
    QCOMPARE(TabCount::at(bar, 1), 0);
    view.setTree(layout::setTabCounted(tree, {}, 0, true));
    bar = qobject_cast<QTabWidget *>(view.widgetAt({}))->tabBar();
    QCOMPARE(TabCount::at(bar, 0), 4);
    QWidget *taken = view.detachCell({0});
    QCOMPARE(TabCount::at(bar, 0), 4);
    view.reattachCell(taken);
    QCOMPARE(TabCount::at(bar, 0), 4);

    view.setTree(layout::setTabCounted(view.tree(), {}, 0, false));
    QCOMPARE(TabCount::at(bar, 0), 0);
    QCOMPARE(TabCount::at(bar, 1), 3);
}

// No list counts for tabs that nobody sees.
void TestLayoutView::countsOnlyInSight()
{
    FakeFactory factory;
    factory.frames = true;
    LayoutView view(&factory);
    view.setTree(layout::setTabCounted(tabs({cell("c"), cell("d")}), {}, 1, true));
    auto *shown = qobject_cast<CellFrame *>(view.cellAt({0}));
    auto *behind = qobject_cast<CellFrame *>(view.cellAt({1}));
    shown->setItemCount(1);
    behind->setItemCount(2);
    QVERIFY(!behind->isItemCountWanted());
    view.show();
    QVERIFY(behind->isItemCountWanted());
    QVERIFY(!shown->isItemCountWanted());
    view.hide();
    QVERIFY(!behind->isItemCountWanted());
}

QTEST_MAIN(TestLayoutView)
#include "tst_layoutview.moc"
