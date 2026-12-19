#pragma once

#include <QAbstractListModel>
#include <QHash>

#include <algorithm>
#include <utility>
#include <vector>

namespace highraven
{

// What the lists of the panels have in common: rows that are known by a key, made again as a whole
// whenever something changes. The model tells its view only what is different, so that the view
// keeps its place and its selection.
class RowModel : public QAbstractListModel
{
    Q_OBJECT

public:
    using QAbstractListModel::QAbstractListModel;

    virtual QString keyAt(int row) const = 0;
    virtual int rowOf(const QString &key) const = 0;

    // With more differences than this, starting again is quicker for the view.
    static constexpr int kMaxSteps = 40;

signals:
    // Around a change of rows, for a view that keeps its place.
    void aboutToUpdate();
    void updated();
};

// Row needs a member `key`, unique in the list, and ==.
template <typename Row>
class RowModelOf : public RowModel
{
public:
    using RowModel::RowModel;

    int rowCount(const QModelIndex &parent = {}) const override
    {
        return parent.isValid() ? 0 : static_cast<int>(m_rows.size());
    }
    QString keyAt(int row) const override
    {
        return contains(row) ? m_rows[size_t(row)].key : QString();
    }
    int rowOf(const QString &key) const override
    {
        for (size_t i = 0; i < m_rows.size(); ++i) {
            if (m_rows[i].key == key)
                return int(i);
        }
        return -1;
    }

    const std::vector<Row> &rows() const { return m_rows; }
    // Null for a row that is not there.
    const Row *at(int row) const { return contains(row) ? &m_rows[size_t(row)] : nullptr; }
    const Row *at(const QModelIndex &index) const { return at(index.row()); }

protected:
    void setRows(std::vector<Row> rows)
    {
        if (rows == m_rows)
            return;
        emit aboutToUpdate();
        if (stepsTo(rows) > kMaxSteps) {
            beginResetModel();
            m_rows = std::move(rows);
            endResetModel();
        } else {
            change(std::move(rows));
        }
        emit updated();
    }

private:
    bool contains(int row) const { return row >= 0 && size_t(row) < m_rows.size(); }

    // About how many rows come, go or move.
    int stepsTo(const std::vector<Row> &rows) const
    {
        QHash<QString, size_t> before;
        before.reserve(qsizetype(m_rows.size()));
        for (size_t i = 0; i < m_rows.size(); ++i)
            before.insert(m_rows[i].key, i);
        int steps = 0;
        size_t kept = 0;
        size_t last = 0;
        for (const Row &row : rows) {
            const auto found = before.constFind(row.key);
            if (found == before.cend()) {
                ++steps;
                continue;
            }
            ++kept;
            if (*found < last)
                ++steps;
            else
                last = *found;
        }
        return steps + int(m_rows.size() - kept);
    }

    void change(std::vector<Row> rows)
    {
        QHash<QString, size_t> wanted;
        wanted.reserve(qsizetype(rows.size()));
        for (size_t i = 0; i < rows.size(); ++i)
            wanted.insert(rows[i].key, i);
        for (int i = int(m_rows.size()) - 1; i >= 0; --i) {
            if (wanted.contains(m_rows[size_t(i)].key))
                continue;
            beginRemoveRows({}, i, i);
            m_rows.erase(m_rows.begin() + i);
            endRemoveRows();
        }
        for (size_t i = 0; i < rows.size(); ++i) {
            if (i >= m_rows.size() || m_rows[i].key != rows[i].key) {
                const int from = rowAfter(i, rows[i].key);
                const int to = int(i);
                if (from < 0) {
                    beginInsertRows({}, to, to);
                    m_rows.insert(m_rows.begin() + to, std::move(rows[i]));
                    endInsertRows();
                    continue;
                }
                if (from == to + 1) {
                    // The row that is here goes down, rather than every later one up.
                    const size_t last = m_rows.size() - 1;
                    const int target = int(std::min(wanted.value(m_rows[i].key), last));
                    beginMoveRows({}, to, to, {}, target + 1);
                    std::rotate(m_rows.begin() + to, m_rows.begin() + to + 1,
                                m_rows.begin() + target + 1);
                } else {
                    beginMoveRows({}, from, from, {}, to);
                    std::rotate(m_rows.begin() + to, m_rows.begin() + from,
                                m_rows.begin() + from + 1);
                }
                endMoveRows();
            }
            if (!(m_rows[i] == rows[i])) {
                m_rows[i] = std::move(rows[i]);
                const QModelIndex changed = index(int(i));
                emit dataChanged(changed, changed);
            }
        }
    }

    int rowAfter(size_t start, const QString &key) const
    {
        for (size_t i = start; i < m_rows.size(); ++i) {
            if (m_rows[i].key == key)
                return int(i);
        }
        return -1;
    }

    std::vector<Row> m_rows;
};

} // namespace highraven
