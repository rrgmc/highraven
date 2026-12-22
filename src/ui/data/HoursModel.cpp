#include "ui/data/HoursModel.h"

#include "ui/data/Texts.h"

#include <QJsonDocument>

#include <algorithm>
#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

HourRows rowsOf(const HoursDay &day)
{
    HourRows all;
    std::vector<HourRow> &rows = all.rows;
    for (const Hour &hour : day.hours) {
        all.countedSeconds += hour.countedSeconds;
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
        heading.countedSeconds = hour.countedSeconds;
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
            row.countedSeconds = session.countedSeconds;
            row.times = session.times;
        }
    }
    return all;
}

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

void HoursModel::setCount(const HoursCount &count)
{
    if (count == m_count)
        return;
    m_count = count;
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
    const auto add = [&query](const QString &name, const QJsonObject &json) {
        query.addQueryItem(name, QString::fromLatin1(QUrl::toPercentEncoding(QString::fromUtf8(
                                     QJsonDocument(json).toJson(QJsonDocument::Compact)))));
    };
    if (!m_filter.isEmpty())
        add(u"filter"_s, m_filter.toJson());
    add(u"count"_s, m_count.toJson());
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
    HourRows shown = rowsOf(day);
    m_counted = shown.countedSeconds;
    setRows(std::move(shown.rows));
}

QVariant HoursModel::data(const QModelIndex &index, int role) const
{
    const HourRow *row = at(index);
    if (!row || (role != Qt::DisplayRole && role != Qt::AccessibleTextRole))
        return {};
    const QString counted = texts::duration(row->countedSeconds);
    if (row->isHeading)
        return u"%1–%2, %3"_s.arg(texts::clock(row->start), texts::clock(row->end), counted);
    return u"%1, %2"_s.arg(row->title, counted);
}

} // namespace highraven
