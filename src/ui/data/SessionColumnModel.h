#pragma once

#include "ui/data/SessionListModel.h"

class QItemSelectionModel;

namespace highraven
{

// One column of a session list whose groups are side by side, or in tabs: the rows of one group of
// the first level, its heading first, which a tab has in its place. The whole list makes the rows,
// and says what can be dropped where.
class SessionColumnModel : public SessionRowModel
{
    Q_OBJECT

public:
    // `selection` is of the whole list: a drag takes all that is selected there.
    SessionColumnModel(SessionListModel &whole, const QItemSelectionModel &selection,
                       QObject *parent = nullptr);

    // Shows the group with these rows of the whole list, and what their drawing goes by.
    void take(int heading, int count, bool showsHeading);
    void clear() { take(0, 0, true); }
    int first() const { return m_first; } // of those that it shows
    int heading() const { return m_heading; }
    bool showsHeading() const { return m_first == m_heading; }

    QModelIndex inWhole(const QModelIndex &index) const;
    // Whether the whole list has a current row, in any column.
    bool isAnyCurrent() const;

    Qt::ItemFlags flags(const QModelIndex &index) const override;
    Qt::DropActions supportedDropActions() const override { return m_whole.supportedDropActions(); }
    QStringList mimeTypes() const override { return m_whole.mimeTypes(); }
    QMimeData *mimeData(const QModelIndexList &indexes) const override;
    bool canDropMimeData(const QMimeData *mime, Qt::DropAction action, int row, int column,
                         const QModelIndex &parent) const override;
    bool dropMimeData(const QMimeData *mime, Qt::DropAction action, int row, int column,
                      const QModelIndex &parent) override;

private:
    // The row that a drop is on, in the whole list. The empty part of a column is its heading.
    QModelIndex dropTarget(int row, const QModelIndex &parent) const;

    SessionListModel &m_whole;
    const QItemSelectionModel &m_selection;
    int m_first = 0;
    int m_heading = 0;
};

} // namespace highraven
