#include "ui/data/UsageModel.h"

#include "ui/data/Texts.h"

#include <algorithm>
#include <iterator>
#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// An account with its lines, before it has its place among the others.
struct Entry {
    std::vector<UsageRow> rows;
    int fullest = -1; // of what is known
};

} // namespace

QString UsageRow::title() const
{
    if (!name.isEmpty())
        return name;
    if (place.isEmpty() || machine.isEmpty())
        return place + machine;
    return place + QStringLiteral(" \u00B7 ") + machine;
}

QString UsageRow::spoken(Time now) const
{
    switch (kind) {
    case Kind::Account:
        return u"%1, %2, %3"_s.arg(title(), texts::agent(agent), texts::readAgo(takenAt, now));
    case Kind::Limit:
        return u"%1: %2"_s.arg(texts::usageLimit(limit), texts::usageOf(limit, now));
    case Kind::Trouble:
        break;
    }
    return texts::usageTrouble(trouble, agent);
}

std::vector<UsageRow> rowsOf(const QList<UsageReading> &readings,
                             const QHash<QString, SessionPointer> &sessions,
                             const UsageSettings &settings, Time now)
{
    std::vector<Entry> entries;
    for (const UsageReading &reading : readings) {
        UsageRow head;
        head.key = reading.agent + u' ' + reading.accountId;
        head.agent = reading.agent;
        head.place = reading.accountPlace;
        head.machine = reading.machine;
        head.takenAt = reading.takenAt;
        head.isOld = reading.isOldAt(now);
        for (const SessionPointer &known : sessions) {
            const Session &session = known->session;
            if (session.agent != reading.agent || session.accountId != reading.accountId)
                continue;
            if (!session.account.isEmpty())
                head.name = session.account;
            if (session.state != SessionState::Ended && !session.archived)
                ++head.sessions;
        }
        if (!settings.filter.agent.matches(head.agent) || !settings.filter.account.matches(head.name))
            continue;

        Entry entry;
        // An agent can have no others, and its account would then say nothing.
        const bool hasWhole = std::ranges::any_of(
            reading.limits, [](const UsageLimit &limit) { return limit.scope.isEmpty(); });
        std::vector<UsageRow> lines;
        for (qsizetype i = 0; i < reading.limits.size(); ++i) {
            const UsageLimit &limit = reading.limits.at(i);
            if (!settings.modelLimits && hasWhole && !limit.scope.isEmpty())
                continue;
            UsageRow line = head;
            line.key += u' ' + QString::number(i);
            line.kind = UsageRow::Kind::Limit;
            line.limit = limit;
            line.shown = limit.shownAt(now);
            if (line.shown == UsageLimit::Shown::Used)
                entry.fullest = std::max(entry.fullest, *limit.used);
            lines.push_back(std::move(line));
        }
        if (lines.empty()) {
            UsageRow line = head;
            line.key += u" trouble"_s;
            line.kind = UsageRow::Kind::Trouble;
            // One that is there and gives nothing to show was not understood.
            line.trouble = reading.trouble == UsageReading::Trouble::None
                               ? UsageReading::Trouble::Unreadable
                               : reading.trouble;
            lines.push_back(std::move(line));
        }
        lines.back().isLast = true;
        entry.rows.push_back(std::move(head));
        std::ranges::move(lines, std::back_inserter(entry.rows));
        entries.push_back(std::move(entry));
    }
    std::ranges::stable_sort(entries, [&settings](const Entry &a, const Entry &b) {
        if (settings.order == UsageOrder::Fullest && a.fullest != b.fullest)
            return a.fullest > b.fullest;
        const UsageRow &one = a.rows.front();
        const UsageRow &other = b.rows.front();
        const int names = one.title().compare(other.title(), Qt::CaseInsensitive);
        return names != 0 ? names < 0 : one.key < other.key;
    });
    std::vector<UsageRow> rows;
    for (Entry &entry : entries)
        std::ranges::move(entry.rows, std::back_inserter(rows));
    return rows;
}

UsageModel::UsageModel(CollectorData &data, QObject *parent) : RowModelOf(parent), m_data(data)
{
    connect(&data, &CollectorData::usageChanged, this, &UsageModel::refresh);
    connect(&data, &CollectorData::reloaded, this, &UsageModel::refresh);
    connect(&data, &CollectorData::sessionsChanged, this, &UsageModel::refresh); // names and counts
    connect(&data, &CollectorData::clockTicked, this, &UsageModel::refresh);
}

void UsageModel::setFilter(const SessionFilter &filter)
{
    m_settings.filter = filter;
    refresh();
}

void UsageModel::setOrder(UsageOrder order)
{
    m_settings.order = order;
    refresh();
}

void UsageModel::setModelLimits(bool shows)
{
    m_settings.modelLimits = shows;
    refresh();
}

void UsageModel::setActive(bool active)
{
    m_isActive = active;
    refresh();
}

void UsageModel::refresh()
{
    if (!m_isActive)
        return;
    setRows(rowsOf(m_data.usage(), m_data.sessions(), m_settings, currentTime()));
    emit changed();
}

QVariant UsageModel::data(const QModelIndex &index, int role) const
{
    const UsageRow *row = at(index);
    if (!row)
        return {};
    if (role == Qt::AccessibleTextRole)
        return row->spoken(currentTime());
    if (role != Qt::DisplayRole)
        return {};
    switch (row->kind) {
    case UsageRow::Kind::Account:
        return row->title();
    case UsageRow::Kind::Limit:
        return texts::usageLimit(row->limit);
    case UsageRow::Kind::Trouble:
        break;
    }
    return texts::usageTrouble(row->trouble, row->agent);
}

} // namespace highraven
