#include "ui/data/SessionColumnModel.h"

#include <QItemSelectionModel>

#include <algorithm>
#include <utility>

namespace highraven
{

SessionColumnModel::SessionColumnModel(SessionListModel &whole,
                                       const QItemSelectionModel &selection, QObject *parent)
    : SessionRowModel(parent), m_whole(whole), m_selection(selection)
{
}

void SessionColumnModel::take(int heading, int count, bool showsHeading)
{
    const bool isNewLook = m_look != m_whole.look() || m_rowsLook != m_whole.rowsLook();
    m_settings = m_whole.settings();
    m_look = m_whole.look();
    m_rowsLook = m_whole.rowsLook();
    m_attention = m_whole.attention();
    m_heading = heading;
    m_first = showsHeading ? heading : heading + 1;
    const auto begin = m_whole.rows().begin();
    std::vector<SessionRow> rows(begin + m_first, begin + heading + count);
    // Under its heading a column is a list of its own, so nothing in it is indented for that group.
    for (SessionRow &row : rows)
        row.depth = std::max(0, row.depth - 1);
    setRows(std::move(rows));
    if (isNewLook)
        emit lookChanged();
}

QModelIndex SessionColumnModel::inWhole(const QModelIndex &index) const
{
    return index.isValid() ? m_whole.index(m_first + index.row(), 0) : QModelIndex();
}

bool SessionColumnModel::isAnyCurrent() const
{
    return m_selection.currentIndex().isValid();
}

Qt::ItemFlags SessionColumnModel::flags(const QModelIndex &index) const
{
    if (index.isValid())
        return m_whole.flags(inWhole(index));
    const SessionRow *heading = rowCount() > 0 ? m_whole.at(m_heading) : nullptr;
    return heading && heading->category ? Qt::ItemIsDropEnabled : Qt::NoItemFlags;
}

QMimeData *SessionColumnModel::mimeData(const QModelIndexList &indexes) const
{
    // A view knows only of what is selected in its own column.
    const QModelIndexList selected = m_selection.selectedIndexes();
    QModelIndexList all;
    for (const QModelIndex &index : indexes) {
        const QModelIndex row = inWhole(index);
        if (selected.contains(row))
            return m_whole.mimeData(selected);
        all << row;
    }
    return m_whole.mimeData(all);
}

QModelIndex SessionColumnModel::dropTarget(int row, const QModelIndex &parent) const
{
    if (parent.isValid())
        return inWhole(parent);
    return row > 0 ? inWhole(index(row - 1, 0)) : m_whole.index(m_heading, 0);
}

bool SessionColumnModel::canDropMimeData(const QMimeData *mime, Qt::DropAction action, int row,
                                         int /*column*/, const QModelIndex &parent) const
{
    return m_whole.canDropMimeData(mime, action, -1, -1, dropTarget(row, parent));
}

bool SessionColumnModel::dropMimeData(const QMimeData *mime, Qt::DropAction action, int row,
                                      int /*column*/, const QModelIndex &parent)
{
    return m_whole.dropMimeData(mime, action, -1, -1, dropTarget(row, parent));
}

} // namespace highraven
