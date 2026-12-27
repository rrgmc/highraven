#include "ui/data/ComputersModel.h"

#include "ui/data/Texts.h"

#include <QSet>

#include <utility>
#include <vector>

namespace highraven
{

using namespace Qt::StringLiterals;

QString ComputerRow::spoken(Time now) const
{
    return u"%1: %2 %3, %4 %5, %6"_s.arg(load.machine, texts::cpu(), texts::share(load.cpu),
                                         texts::memory(), texts::share(load.memory),
                                         texts::readAgo(load.takenAt, now));
}

ComputersModel::ComputersModel(CollectorData &data, QObject *parent)
    : RowModelOf(parent), m_data(data)
{
    connect(&data, &CollectorData::machineLoadsChanged, this, &ComputersModel::refresh);
    connect(&data, &CollectorData::reloaded, this, &ComputersModel::refresh);
    connect(&data, &CollectorData::clockTicked, this, &ComputersModel::refresh);
}

void ComputersModel::setFilter(const SessionFilter &filter)
{
    m_filter = filter;
    refresh();
}

void ComputersModel::setActive(bool active)
{
    m_isActive = active;
    refresh();
}

void ComputersModel::refresh()
{
    if (!m_isActive)
        return;
    const Time now = currentTime();
    std::vector<ComputerRow> rows;
    QSet<QString> keys;
    for (const MachineLoad &load : m_data.machineLoads()) {
        if (!m_filter.machine.matches(load.machine))
            continue;
        QString key = load.machine;
        while (keys.contains(key)) // two computers can have one name
            key += u'\n';
        keys.insert(key);
        rows.push_back({key, load, load.isOldAt(now)});
    }
    setRows(std::move(rows));
    emit changed();
}

QVariant ComputersModel::data(const QModelIndex &index, int role) const
{
    const ComputerRow *row = at(index);
    if (!row)
        return {};
    if (role == Qt::AccessibleTextRole)
        return row->spoken(currentTime());
    return role == Qt::DisplayRole ? row->load.machine : QVariant();
}

} // namespace highraven
