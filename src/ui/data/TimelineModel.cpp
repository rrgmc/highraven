#include "ui/data/TimelineModel.h"

#include "protocol/NoticeText.h"
#include "ui/data/TellingEntries.h"
#include "ui/data/Texts.h"

#include <QDateTime>

#include <algorithm>
#include <functional>
#include <map>
#include <optional>
#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

Time startOf(QDate day)
{
    return Time{std::chrono::milliseconds(day.startOfDay().toMSecsSinceEpoch())};
}

// The rows of what happened, newest first.
std::vector<TimelineRow> entryRows(const QList<Activity> &entries, const SessionTurns &read,
                                   Time look)
{
    const std::vector<Telling> told = tellingOf(entries);
    std::vector<TimelineRow> rows;
    std::optional<int> summed; // the turn whose summary is there
    for (size_t i = 0; i < told.size(); ++i) {
        const Activity &entry = entries.at(qsizetype(i));
        if (!told[i].isTold)
            continue;
        if (entry.kind == ActivityKind::Summary) {
            // The newest one of a turn says what the ones before it said.
            if (summed == read.turnOf[i])
                continue;
            summed = read.turnOf[i];
        }
        if (entry.kind == ActivityKind::Steps && !rows.empty()) {
            Activity &newer = rows.back().entry;
            const bool isSameDay = texts::dayOf(newer.time) == texts::dayOf(entry.time);
            if (newer.kind == ActivityKind::Steps && isSameDay &&
                (newer.time <= look) == (entry.time <= look)) {
                newer.steps = entry.steps + newer.steps;
                continue;
            }
        }
        TimelineRow row;
        row.key = u"at:"_s + entry.cursor;
        row.entry = entry;
        row.waitedSeconds = told[i].waitedSeconds;
        rows.push_back(std::move(row));
    }
    // A clock that was set back can bring a day twice.
    std::ranges::stable_sort(rows, std::ranges::greater{},
                             [](const TimelineRow &row) { return row.entry.time; });
    return rows;
}

} // namespace

QString timelineText(const Activity &entry)
{
    switch (entry.kind) {
    case ActivityKind::State:
        return texts::state(entry);
    case ActivityKind::Summary:
        return entry.summary.simplified();
    case ActivityKind::Notice: {
        const QString why = statusReason(entry.status).simplified();
        return why.isEmpty() ? texts::notice(entry) : texts::notice(entry) + ": "_L1 + why;
    }
    default:
        return texts::activity(entry).simplified();
    }
}

std::vector<TimelineRow> timelineRows(const QList<Activity> &entries, bool isComplete, Time look)
{
    using Kind = TimelineRow::Kind;
    const SessionTurns read = turnsOf(entries);
    std::vector<TimelineRow> happened = entryRows(entries, read, look);

    // A day also has a heading when it has only turns that say nothing.
    std::map<QDate, TimelineRow, std::greater<>> days;
    for (const TimelineRow &row : happened)
        days[texts::dayOf(row.entry.time)];
    for (const SessionTurns::Turn &turn : read.turns) {
        TimelineRow &day = days[texts::dayOf(turn.start)];
        ++day.turns;
        day.waits += turn.waits;
    }

    std::vector<TimelineRow> rows;
    auto next = happened.begin();
    bool isSeen = !isSet(look) || happened.empty() || happened.front().entry.time <= look;
    const auto addLook = [&] {
        isSeen = true;
        TimelineRow row;
        row.kind = Kind::Look;
        row.key = u"look"_s;
        rows.push_back(std::move(row));
    };
    for (auto &[date, heading] : days) {
        const auto isOfTheDay = [&] {
            return next != happened.end() && texts::dayOf(next->entry.time) == date;
        };
        if (!isSeen && isOfTheDay() && next->entry.time <= look)
            addLook();
        heading.kind = Kind::Day;
        heading.key = u"day:"_s + date.toString(Qt::ISODate);
        heading.day = date;
        heading.spells = spellsBetween(read.spells, startOf(date), startOf(date.addDays(1)));
        heading.isFirst = date == days.begin()->first;
        heading.isPartial = !isComplete && date == days.rbegin()->first;
        rows.push_back(std::move(heading));
        for (; isOfTheDay(); ++next) {
            if (!isSeen && next->entry.time <= look)
                addLook();
            rows.push_back(std::move(*next));
        }
    }
    return rows;
}

TimelineModel::TimelineModel(CollectorData &data, const QString &session, QObject *parent)
    : RowModelOf(parent),
      m_loader(data, u"/sessions/%1/history"_s.arg(session), QUrlQuery(u"details=1"_s), this)
{
    connect(&m_loader, &ActivityLoader::entriesChanged, this, &TimelineModel::show);
    connect(&m_loader, &ActivityLoader::changed, this, &TimelineModel::changed);
    // A page that has only changes of state brings no row, and then the view does not ask for the
    // next one.
    connect(&m_loader, &ActivityLoader::moreLoaded, this, [this] {
        if (rowCount() <= m_rowsBefore)
            fetchMore({});
    });
    m_loader.start();
}

void TimelineModel::show()
{
    setRows(timelineRows(m_loader.entries(), m_loader.isComplete(), m_look));
}

void TimelineModel::setLook(Time look)
{
    m_look = look;
    show();
}

QVariant TimelineModel::data(const QModelIndex &index, int role) const
{
    const TimelineRow *row = at(index);
    if (!row || (role != Qt::DisplayRole && role != Qt::AccessibleTextRole))
        return {};
    switch (row->kind) {
    case TimelineRow::Kind::Day:
        return texts::day(row->day, texts::dayOf(currentTime()));
    case TimelineRow::Kind::Look:
        return texts::lookedHere();
    case TimelineRow::Kind::Entry:
        break;
    }
    const QString text = u"%1 %2"_s.arg(texts::clock(row->entry.time), timelineText(row->entry));
    return row->waitedSeconds < 0 ? text : text + ", "_L1 + texts::waited(row->waitedSeconds);
}

bool TimelineModel::canFetchMore(const QModelIndex &parent) const
{
    return !parent.isValid() && (m_isNearEnd || rowCount() == 0) && m_loader.canLoadMore();
}

void TimelineModel::fetchMore(const QModelIndex &parent)
{
    if (!canFetchMore(parent))
        return;
    m_rowsBefore = rowCount();
    m_loader.loadMore();
}

} // namespace highraven
