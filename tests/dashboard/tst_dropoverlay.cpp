// Copied from tests/layout/tst_layout_editor.cpp of mirante-core
// (https://github.com/rrgmc/mirante-core), and adapted: the drag data, and the zones under a drag.
// Copyright (c) 2026 Rangel Reale, MIT license: licenses/mirante-core.txt
#include "FakePanels.h"
#include "dashboard/layout/CellFactory.h"
#include "dashboard/layout/DropOverlay.h"
#include "dashboard/layout/DropOverlayTarget.h"
#include "dashboard/layout/LayoutView.h"
#include "support/Wait.h"

#include <QDragEnterEvent>
#include <QMimeData>
#include <QSignalSpy>
#include <QTabBar>
#include <QTabWidget>
#include <QUrl>

using namespace highraven;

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

// a | tabs [ b | c, d ]
LayoutNode sample()
{
    LayoutNode tabs;
    tabs.kind = LayoutNode::Kind::Tabs;
    tabs.children = {splitOf({panelCell("b"), panelCell("c")}), panelCell("d")};
    tabs.titles = {"One", "Two"};
    return splitOf({panelCell("a"), tabs});
}

template <typename Event>
bool send(QWidget *to, const QPoint &at, const QMimeData *data,
          Qt::KeyboardModifiers modifiers = Qt::NoModifier)
{
    Event event(at, Qt::CopyAction | Qt::MoveAction, data, Qt::LeftButton, modifiers);
    QApplication::sendEvent(to, &event);
    return event.isAccepted();
}

} // namespace

class DropOverlayTest : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        view = std::make_unique<LayoutView>(&factory);
        view->resize(800, 600);
        view->setTree(sample());
        view->show();
        QVERIFY(testing::waitForWindowExposed(view.get()));
        view->setEditMode(true);
        mime = dragMimeData({"beta", std::nullopt});
    }

    void cleanup() { view.reset(); }

    void dragData()
    {
        const DragPayload move{QString(), DragSource{"work", {1, 0, 2}, "p"}};
        const std::unique_ptr<QMimeData> data = dragMimeData(move);
        QVERIFY(data->hasFormat(QLatin1String(dragMimeType)));
        QVERIFY(dragPayload(data.get()) == move);
        QVERIFY(dragPayload(mime.get()) == (DragPayload{"beta", std::nullopt}));

        QVERIFY(!dragPayload(nullptr));
        const QMimeData empty;
        QVERIFY(!dragPayload(&empty));
        for (const char *bad : {"not json", "[1, 2]", "{}", "{\"type\": 3}",
                                "{\"dashboard\": \"d\", \"path\": [0, -1]}",
                                "{\"dashboard\": \"d\", \"path\": [0.5]}",
                                "{\"dashboard\": \"d\", \"path\": 3}", "{\"path\": [0]}"}) {
            QMimeData text;
            text.setData(QLatin1String(dragMimeType), bad);
            QVERIFY2(!dragPayload(&text), bad);
        }
    }

    void zones()
    {
        QWidget *cell = view->cellAt({0});
        const QRect rect(cell->mapTo(view.get(), QPoint(0, 0)), cell->size());
        const auto zoneAt = [&](double x, double y) {
            return dropHitAt(view.get(), QPoint(rect.left() + int(rect.width() * x),
                                                rect.top() + int(rect.height() * y)));
        };

        auto hit = zoneAt(0.5, 0.5);
        QVERIFY(hit);
        QCOMPARE(hit->target.path, NodePath{0});
        QCOMPARE(hit->target.zone.kind, DropZone::Kind::Center);
        QVERIFY(rect.contains(hit->highlight));

        const auto checkEdge = [&](double x, double y, Edge expected) {
            const auto edgeHit = zoneAt(x, y);
            QVERIFY(edgeHit);
            QCOMPARE(edgeHit->target.zone.kind, DropZone::Kind::Edge);
            QCOMPARE(edgeHit->target.zone.edge, expected);
        };
        checkEdge(0.1, 0.5, Edge::Left);
        checkEdge(0.9, 0.5, Edge::Right);
        checkEdge(0.5, 0.1, Edge::Top);
        checkEdge(0.5, 0.9, Edge::Bottom);
        checkEdge(0.05, 0.2, Edge::Left); // the nearest edge wins

        // With Ctrl held, the whole cell is one Replace zone, even at its edge.
        for (const QPoint offset : {QPoint(5, 5), QPoint(rect.width() / 2, rect.height() / 2)}) {
            const auto replace = dropHitAt(view.get(), rect.topLeft() + offset, true);
            QVERIFY(replace);
            QCOMPARE(replace->target.path, NodePath{0});
            QCOMPARE(replace->target.zone.kind, DropZone::Kind::Replace);
            QCOMPARE(replace->highlight, rect);
        }
    }

    void tabBarZones()
    {
        auto *tabWidget = view->findChild<QTabWidget *>();
        const QTabBar *bar = tabWidget->tabBar();
        const QPoint second = bar->mapTo(view.get(), bar->tabRect(1).center());
        // Before the middle of the second tab is index 1.
        auto hit = dropHitAt(view.get(), second - QPoint(2, 0));
        QVERIFY(hit);
        QCOMPARE(hit->target.path, NodePath{1});
        QCOMPARE(hit->target.zone.kind, DropZone::Kind::TabBar);
        QCOMPARE(hit->target.zone.tabIndex, 1);
        hit = dropHitAt(view.get(), second + QPoint(2, 0));
        QVERIFY(hit);
        QCOMPARE(hit->target.zone.tabIndex, 2);
        // The free space after the last tab.
        const QRect area(tabWidget->mapTo(view.get(), QPoint(0, 0)), tabWidget->size());
        hit = dropHitAt(view.get(), QPoint(area.right() - 2, second.y()));
        QVERIFY(hit);
        QCOMPARE(hit->target.zone.tabIndex, 2);

        // Inside the current tab, the cell of the split under the cursor.
        QWidget *cell = view->cellAt({1, 0, 1});
        QVERIFY(cell && cell->isVisible());
        hit = dropHitAt(view.get(), cell->mapTo(view.get(), cell->rect().center()));
        QVERIFY(hit);
        QCOMPARE(hit->target.path, (NodePath{1, 0, 1}));
    }

    void dropped()
    {
        auto *overlay = new DropOverlay(view.get());
        QSignalSpy spy(overlay, &DropOverlay::dropped);
        const QPoint at = centerOf(view->cellAt({0}));

        QVERIFY(send<QDragEnterEvent>(view.get(), at, mime.get()));
        QVERIFY(overlay->isVisible());
        send<QDropEvent>(view.get(), at, mime.get());
        QVERIFY(!overlay->isVisible());
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.at(0).at(0).value<DropTarget>().path, NodePath{0});

        send<QDragEnterEvent>(view.get(), at, mime.get(), Qt::ControlModifier);
        send<QDropEvent>(view.get(), at, mime.get(), Qt::ControlModifier);
        QCOMPARE(spy.at(1).at(0).value<DropTarget>().zone.kind, DropZone::Kind::Replace);

        // A locked dashboard refuses every move and the drop.
        view->setEditMode(false);
        send<QDragEnterEvent>(view.get(), at, mime.get());
        QVERIFY(!overlay->isVisible());
        QVERIFY(!send<QDragMoveEvent>(view.get(), at, mime.get()));
        send<QDropEvent>(view.get(), at, mime.get());
        QCOMPARE(spy.count(), 2);

        // Unless it is unlocked for it.
        connect(view.get(), &LayoutView::draggedOverLocked, this,
                [this] { view->setEditMode(true); });
        send<QDragEnterEvent>(view.get(), at, mime.get());
        QVERIFY(overlay->isVisible());
        send<QDropEvent>(view.get(), at, mime.get());
        QCOMPARE(spy.count(), 3);
    }

    // A panel that takes drags itself does not keep one of ours from the overlay. Other drags still
    // reach it.
    void seesDragsOverPanelsThatTakeDrags()
    {
        auto *overlay = new DropOverlay(view.get());
        QSignalSpy spy(overlay, &DropOverlay::dropped);
        QWidget *cell = view->cellAt({0});
        auto *body = new QWidget(cell);
        body->setAcceptDrops(true);
        body->setGeometry(cell->rect());
        body->show();
        const QPoint at = body->rect().center();

        QVERIFY(send<QDragEnterEvent>(body, at, mime.get()));
        QVERIFY(overlay->isVisible());
        send<QDropEvent>(body, at, mime.get());
        QVERIFY(!overlay->isVisible());
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.at(0).at(0).value<DropTarget>().path, NodePath{0});

        QMimeData file;
        file.setUrls({QUrl(QStringLiteral("file:///a.txt"))});
        send<QDragEnterEvent>(body, at, &file);
        QVERIFY(!overlay->isVisible());
    }

    // So its content can take the drop.
    void holdingOverATabOpensIt()
    {
        new DropOverlay(view.get());
        auto *tabWidget = view->findChild<QTabWidget *>();
        const QTabBar *bar = tabWidget->tabBar();
        const QPoint at = bar->mapTo(view.get(), bar->tabRect(1).center());
        send<QDragEnterEvent>(view.get(), at, mime.get());
        send<QDragMoveEvent>(view.get(), at, mime.get());
        QCOMPARE(tabWidget->currentIndex(), 0);
        QTRY_COMPARE_WITH_TIMEOUT(tabWidget->currentIndex(), 1, DropOverlay::tabOpenDelay * 5);
        QDragLeaveEvent leave;
        QApplication::sendEvent(view.get(), &leave);
    }

    void asksWhetherADropIsPossible()
    {
        auto *overlay = new DropOverlay(view.get());
        QSignalSpy spy(overlay, &DropOverlay::dropped);
        int asked = 0;
        overlay->setAcceptor([&asked](const DropTarget &, const DragPayload &) {
            ++asked;
            return false;
        });
        const QPoint at = centerOf(view->cellAt({0}));
        send<QDragEnterEvent>(view.get(), at, mime.get());
        QVERIFY(!send<QDragMoveEvent>(view.get(), at, mime.get())); // the cursor shows it
        QVERIFY(asked > 0);
        send<QDropEvent>(view.get(), at, mime.get());
        QCOMPARE(spy.count(), 0);
    }

private:
    QPoint centerOf(const QWidget *cell) const
    {
        return cell->mapTo(view.get(), cell->rect().center());
    }

    PlainFactory factory;
    std::unique_ptr<LayoutView> view;
    std::unique_ptr<QMimeData> mime;
};

QTEST_MAIN(DropOverlayTest)
#include "tst_dropoverlay.moc"
