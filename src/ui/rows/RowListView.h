#pragma once

#include "platform/core/SteadyClock.h"
#include "ui/rows/BusyMotion.h"

#include <QColor>
#include <QListView>
#include <QPointer>
#include <QRegion>
#include <QSet>
#include <QTimer>
#include <QUrl>

#include <functional>

class QScrollArea;
class QScrollBar;

namespace highraven
{

class RowDelegate;
class RowModel;
struct RowDrawing;

// The list of a panel: rows of different heights, drawn by a RowDelegate. When rows come, go or
// move, what the user looks at stays where it is, and so does the selection.
class RowListView : public QListView
{
    Q_OBJECT

public:
    RowListView(RowModel *model, RowDelegate *delegate, QWidget *parent = nullptr);

    // Opens the address of a pull request in the browser. A test puts its own here.
    void setOpenLink(std::function<void(const QUrl &)> open) { m_openLink = std::move(open); }

    // While clicked() is told: whether the click was on a link, which opens by itself.
    bool isOnLink() const { return !m_pressedLink.isEmpty(); }

    // For another height of the same rows. What is at the top stays there.
    void placeAgain();

    // Places and draws the rows again: with time alone, one can have fewer lines.
    void showTimeAgain();

    // The rows with these keys flash twice, and are then as before. With less motion, they only
    // have the color for as long. An invalid one is that of a selection. Out of sight, nothing
    // happens.
    void flash(const QStringList &keys, const QColor &color);
    bool isFlashing(const QString &key) const { return m_flashing.contains(key); }

    // As high as all its rows, to scroll with the page that it is in, or null to scroll by itself.
    // The page must be above it already. What loads more rows at the end has to look at the page's
    // scroll bar then, as the last row is always inside of the view.
    void setPage(QScrollArea *page);

    void scrollTo(const QModelIndex &index, ScrollHint hint = EnsureVisible) override;

    QSize minimumSizeHint() const override { return {60, 40}; }
    QSize sizeHint() const override { return {320, 240}; }

signals:
    void rowOpened(const QModelIndex &index); // a double click
    // One of the keys that go from row to row has done so.
    void currentMoved(const QModelIndex &index);
    void middleClicked(const QModelIndex &index, Qt::KeyboardModifiers modifiers);
    void returnPressed(const QModelIndex &index);
    // The right or the left key, on a row that can be opened out.
    void expandRequested(const QModelIndex &index, bool isExpanded);

protected:
    // Where the rows begin, under what covers the top of the list.
    virtual int topOfRows() const { return 0; }

    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void scrollContentsBy(int dx, int dy) override;
    void paintEvent(QPaintEvent *event) override;
    void timerEvent(QTimerEvent *event) override;
    void updateGeometries() override;

private:
    // The top of what is in sight, and the bar that moves it: of the page, or its own.
    int topInSight() const;
    QScrollBar *scrollingBar() const;
    // Places the rows, and the page around them, so that the bar can go where it has to.
    void settle();
    // After painting a row at this place.
    void painted(const RowDrawing &drawing, const QPoint &at);
    void remember();
    void restore();
    QUrl linkAt(const QPoint &position) const;
    QColor flashOf(const QModelIndex &index) const; // at this moment
    void stepFlash();

    RowModel *m_model;
    RowDelegate *m_delegate;
    std::function<void(const QUrl &)> m_openLink;
    QPointer<QScrollArea> m_page;
    QUrl m_pressedLink;
    BusyDots m_dots{viewport(), this};
    QTimer m_changes;             // until the first of the rows below looks different by itself
    QRegion m_changing;           // these rows, painted since it last ran out
    bool m_middlePressed = false; // the middle button, or Option/Alt and the left one, is down
    QString m_middleKey;          // of the row that it went down on

    QSet<QString> m_flashing; // the keys of the rows
    QColor m_flashColor;
    SteadyClock::time_point m_flashStart;
    QTimer m_flashSteps;

    // Around a change of rows.
    QString m_topKey; // of the first row in sight; empty when the list is at its start
    int m_topOffset = 0;
    QStringList m_selectedKeys;
    QString m_currentKey;
    bool m_wasReset = false;
};

} // namespace highraven
