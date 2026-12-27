#pragma once

#include "protocol/MachineLoad.h"
#include "protocol/SessionFilter.h"
#include "ui/data/CollectorData.h"
#include "ui/data/RowModel.h"

namespace highraven
{

// A computer, and how busy it is.
struct ComputerRow {
    QString key;
    MachineLoad load;
    bool isOld = false; // it told nothing for a while

    // All that the line says, in words, for a screen reader.
    QString spoken(Time now) const;

    bool operator==(const ComputerRow &) const = default;
};

// The computers by name, from the copy of the collector's readings.
class ComputersModel : public RowModelOf<ComputerRow>
{
    Q_OBJECT

public:
    explicit ComputersModel(CollectorData &data, QObject *parent = nullptr);

    // Only the machine of the filter counts: the rest is of sessions.
    void setFilter(const SessionFilter &filter);
    void setActive(bool active);

    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;

signals:
    void changed(); // also with time alone

private:
    void refresh();

    CollectorData &m_data;
    SessionFilter m_filter;
    bool m_isActive = false;
};

} // namespace highraven
