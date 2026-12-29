#pragma once

#include "protocol/SessionFilter.h"
#include "protocol/Usage.h"
#include "ui/data/CollectorData.h"
#include "ui/data/PanelSettings.h"
#include "ui/data/RowModel.h"

#include <vector>

namespace highraven
{

// A line of the account usage: an account, one of its limits, or why it has none.
struct UsageRow {
    enum class Kind { Account, Limit, Trouble };

    QString key;
    Kind kind = Kind::Account;
    QString agent;
    QString name;    // the account's; empty while it has none
    QString place;   // where it is signed in
    QString machine; // the one that read it
    Time takenAt{};
    bool isOld = false;
    bool isLast = false; // of its account

    int sessions = 0; // of an account: those neither ended nor archived

    UsageLimit limit;
    UsageLimit::Shown shown = UsageLimit::Shown::Unknown; // now
    UsageReading::Trouble trouble = UsageReading::Trouble::None;

    // The account's name, or where it is.
    QString title() const;
    // All that the line says, in words, for a screen reader.
    QString spoken(Time now) const;

    bool operator==(const UsageRow &) const = default;
};

// The lines of all readings, each account with its limits. Of the settings the filter has to be the
// one that counts, also with those around the panel.
std::vector<UsageRow> rowsOf(const QList<UsageReading> &readings,
                             const QHash<QString, SessionPointer> &sessions,
                             const UsageSettings &settings, Time now);

// How much of each account's plan is used, from the copy of the collector's readings.
class UsageModel : public RowModelOf<UsageRow>
{
    Q_OBJECT

public:
    explicit UsageModel(CollectorData &data, QObject *parent = nullptr);

    // Only the account and the agent of the filter count: a limit is of no session.
    void setFilter(const SessionFilter &filter);
    void setOrder(UsageOrder order);
    void setModelLimits(bool shows);
    void setActive(bool active);

    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;

signals:
    void changed(); // also with time alone

private:
    void refresh();

    CollectorData &m_data;
    UsageSettings m_settings;
    bool m_isActive = false;
};

} // namespace highraven
