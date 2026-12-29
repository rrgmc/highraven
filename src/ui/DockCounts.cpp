#include "ui/DockCounts.h"

#include "ui/data/CollectorData.h"
#include "ui/data/OldSettings.h"
#include "ui/data/PanelSettings.h"

#include <QJsonArray>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// The left one as version 1.14 had it at first and wrote it with any other setting: the pull
// requests that wait for me, which are no status any more.
bool isOldLeft(const QJsonValue &filter)
{
    static const QJsonObject old{
        {"status"_L1,
         QJsonObject{{"include"_L1, QJsonArray{"pr_blocked"_L1, "ready_to_merge"_L1}}}}};
    return filter == old;
}

DockCount countFromJson(const QJsonObject &json, const DockCount &standard)
{
    const QJsonValue filter = json.value("filter"_L1);
    return {json.value("on"_L1).toBool(standard.isOn),
            filter.isObject() ? SessionFilter::fromJson(withOneStatus(filter.toObject()))
                              : standard.filter};
}

QJsonObject countToJson(const DockCount &count, QJsonObject stored)
{
    stored.insert("on"_L1, count.isOn);
    // Also when it is empty: without one the standard filter would come back.
    stored.insert("filter"_L1,
                  filterToJson(count.filter, withOneStatus(stored.value("filter"_L1).toObject())));
    return stored;
}

} // namespace

DockCounts DockCounts::standard()
{
    DockCounts counts;
    counts.right.isOn = true;
    counts.right.filter.status.include = {toText(SessionStatus::Kind::NeedsYou)};
    counts.left.filter.status.include = {toText(SessionStatus::Kind::Finished)};
    return counts;
}

DockCounts DockCounts::fromJson(const QJsonObject &json)
{
    const DockCounts usual = standard();
    QJsonObject left = json.value("left"_L1).toObject();
    if (isOldLeft(left.value("filter"_L1)))
        left.remove("filter"_L1);
    return {countFromJson(left, usual.left),
            countFromJson(json.value("right"_L1).toObject(), usual.right)};
}

QJsonObject DockCounts::toJson(const QJsonObject &stored) const
{
    QJsonObject json = stored;
    json.insert("left"_L1, countToJson(left, stored.value("left"_L1).toObject()));
    json.insert("right"_L1, countToJson(right, stored.value("right"_L1).toObject()));
    return json;
}

DockCounter::DockCounter(const CollectorData &data, QObject *parent) : QObject(parent), m_data(data)
{
    connect(&data, &CollectorData::reloaded, this, &DockCounter::count);
    connect(&data, &CollectorData::sessionsChanged, this, &DockCounter::count);
    connect(&data, &CollectorData::clockTicked, this, &DockCounter::count); // a filter by age
}

void DockCounter::setCounts(const DockCounts &counts)
{
    m_counts = counts;
    count();
}

void DockCounter::count()
{
    const Time now = m_data.asOf();
    const auto matching = [&](const DockCount &wanted) {
        if (!wanted.isOn)
            return 0;
        return int(std::ranges::count_if(m_data.sessions(), [&](const SessionPointer &known) {
            const Session &session = known->session;
            // One that is out of my way counts nowhere, unless its level is asked for.
            return !session.archived &&
                   (!session.isApart() || !wanted.filter.attention.isEmpty()) &&
                   wanted.filter.matches(session, now);
        }));
    };
    const int left = matching(m_counts.left);
    const int right = matching(m_counts.right);
    if (left == m_left && right == m_right)
        return;
    m_left = left;
    m_right = right;
    emit changed(left, right);
}

} // namespace highraven
