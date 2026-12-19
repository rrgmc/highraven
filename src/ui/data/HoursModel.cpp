#include "ui/data/HoursModel.h"

#include "ui/data/Texts.h"

#include <QJsonDocument>

#include <algorithm>
#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

HoursModel::HoursModel(CollectorData &data, QObject *parent)
    : RowModelOf(parent), m_data(data), m_refresher([this] { refresh(); }, this)
{
    connect(&data, &CollectorData::activityChanged, &m_refresher, &Refresher::ask);
    connect(&data, &CollectorData::reloaded, this, [this] {
        if (!m_data.isLoaded()) { // another collector
            m_isLoaded = false;
            m_error.clear();
            show({});
            emit changed();
        }
        askAgain();
    });
    // The working times of today go on.
    connect(&data, &CollectorData::clockTicked, this, [this] {
        if (isToday())
            m_refresher.ask();
    });
    m_refresher.ask();
}

HoursModel::~HoursModel()
{
    CollectorClient::cancel(m_reply);
}

void HoursModel::setFilter(const SessionFilter &filter)
{
    if (filter == m_filter)
        return;
    m_filter = filter;
    askAgain();
}

void HoursModel::setDay(QDate day)
{
    if (day == m_day)
        return;
    m_day = day;
    askAgain();
}

void HoursModel::askAgain()
{
    CollectorClient::cancel(std::exchange(m_reply, nullptr));
    m_refresher.askNow();
}

void HoursModel::refresh()
{
    if (!m_data.isLive()) {
        m_refresher.done(); // it is asked for again once there is a connection
        return;
    }
    QUrlQuery query;
    if (m_day.isValid())
        query.addQueryItem(u"day"_s, m_day.toString(Qt::ISODate));
    if (!m_filter.isEmpty()) {
        query.addQueryItem(u"filter"_s,
                           QString::fromLatin1(QUrl::toPercentEncoding(QString::fromUtf8(
                               QJsonDocument(m_filter.toJson()).toJson(QJsonDocument::Compact)))));
    }
    m_reply = m_data.client().get(u"/hours"_s, query, this, [this](const auto &answer) {
        m_reply = nullptr;
        m_error = answer.error;
        if (answer.ok()) {
            m_isLoaded = true;
            show(HoursDay::fromJson(answer.json));
        }
        emit changed();
        m_refresher.done();
    });
}

void HoursModel::show(const HoursDay &day)
{
    m_shownDay = QDate::fromString(day.day, Qt::ISODate);
    m_today = QDate::fromString(day.today, Qt::ISODate);
    m_firstDay = QDate::fromString(day.firstDay, Qt::ISODate);
    m_worked = 0;
    std::vector<HourRow> rows;
    for (const Hour &hour : day.hours) {
        m_worked += hour.workedSeconds;
        HourRow heading;
        heading.key = timeToText(hour.start);
        heading.isHeading = true;
        heading.start = hour.start;
        heading.end = hour.end;
        heading.isCurrent = hour.isCurrent;
        heading.needsInput = hour.needsInput;
        heading.stuck = hour.stuck;
        heading.ended = hour.ended;
        heading.workedSeconds = hour.workedSeconds;
        rows.push_back(heading);

        // One line for each session: those of the digest in its order, then the others.
        const auto first = rows.size();
        const auto add = [&](const auto &from) -> HourRow & {
            HourRow row;
            row.key = heading.key + u' ' + from.sessionId;
            row.sessionId = from.sessionId;
            row.title = from.title;
            row.project = from.project;
            row.machine = from.machine;
            return rows.emplace_back(std::move(row));
        };
        for (const DigestLine &line : hour.lines) {
            HourRow &row = add(line);
            row.summary = line.summary;
            row.state = line.state;
            row.isStuck = line.stuck;
        }
        for (const HourSession &session : hour.sessions) {
            const auto known = std::find_if(
                rows.begin() + qsizetype(first), rows.end(),
                [&session](const HourRow &row) { return row.sessionId == session.sessionId; });
            HourRow &row = known != rows.end() ? *known : add(session);
            row.workedSeconds = session.times.worked;
        }
    }
    setRows(std::move(rows));
}

QVariant HoursModel::data(const QModelIndex &index, int role) const
{
    const HourRow *row = at(index);
    if (!row || (role != Qt::DisplayRole && role != Qt::AccessibleTextRole))
        return {};
    const QString worked = tr("%1 worked").arg(texts::duration(row->workedSeconds));
    if (row->isHeading)
        return u"%1–%2, %3"_s.arg(texts::clock(row->start), texts::clock(row->end), worked);
    return u"%1, %2"_s.arg(row->title, worked);
}

} // namespace highraven
