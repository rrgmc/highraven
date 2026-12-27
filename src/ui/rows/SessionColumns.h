#pragma once

#include "ui/data/SessionListModel.h"

#include <QBasicTimer>
#include <QItemSelectionModel>
#include <QScrollArea>

#include <memory>
#include <vector>

namespace highraven
{

class SessionColumnModel;
class SessionColumnView;
class SessionContext;

// The groups of the first level of a session list side by side, each in a list of its own that
// scrolls down by itself. The model of the whole list makes the rows, and there is one selection
// and one current row, those of the whole list: the columns only show their part of both.
class SessionColumns : public QScrollArea
{
    Q_OBJECT

public:
    // What a column has at least. With more room the open ones share it.
    static constexpr int kLeastWidth = 300;

    SessionColumns(SessionListModel &whole, QItemSelectionModel &selection,
                   const SessionContext &context, QWidget *parent = nullptr);
    ~SessionColumns() override;

    // Off, there are no columns, and nothing is done for them.
    void setOn(bool on);
    bool isOn() const { return m_isOn; }

    // The row in the whole list of one of a column, or of the whole list already.
    static QModelIndex inWhole(const QModelIndex &index);

    std::vector<SessionColumnView *> columns() const; // from the left
    // Scrolls to a row of the whole list, sideways and down.
    void reveal(const QModelIndex &index);
    void showTimeAgain();
    void repaintAll();

    QSize minimumSizeHint() const override { return {60, 40}; }
    QSize sizeHint() const override { return {320, 240}; }

signals:
    // A new view, for who listens to what is done in it. It is kept when its group goes, and shows
    // another one later.
    void columnMade(SessionColumnView *view);

protected:
    void resizeEvent(QResizeEvent *event) override;
    void showEvent(QShowEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    void timerEvent(QTimerEvent *event) override;

private:
    struct Link; // what the selections of the columns share
    class ColumnSelection;
    class Ground;
    struct Column {
        SessionColumnModel *model = nullptr;
        SessionColumnView *view = nullptr;
        ColumnSelection *selection = nullptr;
        QString path; // of its group
    };

    Column make();
    void takeRows();
    void takeSelection();
    void takeCurrent();
    void arrange();
    // The column with the current row is the one that the Tab key and setFocus() go to.
    void placeFocus();
    void goSideways(const SessionColumnView *from, int step, bool extends);
    void selectRange(QItemSelectionModel::SelectionFlags command);
    void bringInSight(const SessionColumnView &view);
    const Column *columnOf(int row) const; // of the whole list
    void dragAt(int x);                    // near an end, it scrolls

    SessionListModel &m_whole;
    QItemSelectionModel &m_selection;
    const SessionContext &m_context;
    std::unique_ptr<Link> m_link;
    Ground *m_ground = nullptr;
    std::vector<Column> m_columns;
    // Those whose group is gone. A view can be in the middle of a drag or a menu then, so none is
    // deleted.
    std::vector<Column> m_spare;
    QString m_toReveal; // the key of a row, once this is shown
    QBasicTimer m_dragScroll;
    int m_dragStep = 0;
    bool m_isOn = false;
    bool m_isChanging = false; // the whole list has new rows, and the columns do not yet
};

} // namespace highraven
