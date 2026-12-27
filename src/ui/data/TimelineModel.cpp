#include "ui/data/TimelineModel.h"

#include "protocol/NoticeText.h"
#include "ui/data/Texts.h"

#include <QDateTime>

#include <algorithm>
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

qint64 secondsBetween(Time from, Time to)
{
    return std::chrono::duration_cast<std::chrono::seconds>(to - from).count();
}

// These tell of what the turn says itself.
bool isToldByTheTurn(const Activity &notice)
{
    const QString &kind = notice.detail;
    return kind == "needs_input"_L1 || kind == "may_need_input"_L1 || kind == "error"_L1 ||
           kind == "stuck"_L1 || kind == "turn_finished"_L1;
}

QString textOf(const Activity &entry)
{
    if (entry.kind != ActivityKind::Notice)
        return texts::activity(entry);
    const QString why = statusReason(entry.status);
    return why.isEmpty() ? texts::notice(entry) : texts::notice(entry) + ": "_L1 + why;
}

// A line for each text, with how often it was, in the order of the first ones.
class Lines
{
public:
    void add(TimelineLine::Kind kind, const Activity &entry, const QUrl &link = {})
    {
        const QString text = textOf(entry).simplified();
        const QString told = u"%1 %2"_s.arg(texts::clock(entry.time), text);
        const auto same = std::ranges::find_if(m_lines, [&](const Counted &line) {
            return line.line.kind == kind && line.line.text == text;
        });
        if (same == m_lines.end()) {
            m_lines.push_back({{kind, text, told, link}, 1});
            return;
        }
        ++same->count;
        same->line.toolTip += u'\n' + told;
    }

    void moveTo(std::vector<TimelineLine> &lines)
    {
        for (Counted &counted : m_lines) {
            if (counted.count > 1)
                counted.line.text = texts::times(counted.line.text, counted.count);
            lines.push_back(std::move(counted.line));
        }
        m_lines.clear();
    }

private:
    struct Counted {
        TimelineLine line;
        int count;
    };
    std::vector<Counted> m_lines;
};

// When the last of it happened, its end too.
Time newestOf(const SessionTurns::Item &item)
{
    if (!item.turn)
        return item.moment.time;
    return std::max(item.turn->entries.back().time, item.turn->end);
}

std::vector<TimelineRow> entryRows(const SessionTurn &turn)
{
    std::vector<TimelineRow> rows;
    for (size_t i = 0; i < turn.entries.size(); ++i) {
        TimelineRow row;
        row.kind = TimelineRow::Kind::Entry;
        row.entry = turn.entries[i];
        row.key = u"in:"_s + row.entry.cursor;
        row.isFirst = i == 0;
        row.isLast = i + 1 == turn.entries.size();
        if (row.entry.kind == ActivityKind::State) {
            const auto next = std::find_if(
                turn.entries.begin() + qptrdiff(i) + 1, turn.entries.end(),
                [](const Activity &entry) { return entry.kind == ActivityKind::State; });
            const Time until = next == turn.entries.end() ? turn.end : next->time;
            if (isSet(until))
                row.seconds = secondsBetween(row.entry.time, until);
        }
        rows.push_back(std::move(row));
    }
    return rows;
}

} // namespace

std::vector<TimelineLine> linesOf(const SessionTurn &turn)
{
    using Kind = TimelineLine::Kind;
    std::vector<TimelineLine> lines;
    // The newest one says what the ones before it said.
    const auto summary =
        std::find_if(turn.entries.rbegin(), turn.entries.rend(),
                     [](const Activity &entry) { return entry.kind == ActivityKind::Summary; });
    if (summary != turn.entries.rend())
        lines.push_back({Kind::Summary, summary->summary.simplified(), summary->summary, {}});

    Lines failures;
    Lines links;
    Lines needs;
    Lines notices;
    Lines compactions;
    Activity steps;
    for (const Activity &entry : turn.entries) {
        switch (entry.kind) {
        case ActivityKind::Need:
            if (entry.failure)
                failures.add(Kind::Failure, entry);
            else
                needs.add(Kind::Need, entry);
            break;
        case ActivityKind::Steps:
            steps.kind = ActivityKind::Steps;
            steps.steps += entry.steps;
            break;
        case ActivityKind::Pull:
            links.add(Kind::Pull, entry, QUrl(entry.pull));
            break;
        case ActivityKind::Tag:
            links.add(Kind::Tag, entry);
            break;
        case ActivityKind::Compact:
            compactions.add(Kind::Compact, entry);
            break;
        case ActivityKind::Notice:
            if (!isToldByTheTurn(entry))
                notices.add(Kind::Notice, entry);
            break;
        case ActivityKind::Start:
        case ActivityKind::State:
        case ActivityKind::Stuck:
        case ActivityKind::Summary:
        case ActivityKind::End:
            break;
        }
    }
    failures.moveTo(lines);
    if (!steps.steps.isEmpty())
        lines.push_back({Kind::Steps, texts::activity(steps), steps.steps.join(u'\n'), {}});
    links.moveTo(lines);
    needs.moveTo(lines);
    notices.moveTo(lines);
    compactions.moveTo(lines);

    if (lines.size() > size_t(TimelineModel::kMostLines)) {
        const auto rest = lines.begin() + TimelineModel::kMostLines - 1;
        QStringList left;
        for (auto line = rest; line != lines.end(); ++line)
            left << line->text;
        lines.erase(rest, lines.end());
        lines.push_back({Kind::More, texts::more(int(left.size())), left.join(u'\n'), {}});
    }
    return lines;
}

std::vector<TimelineRow> timelineRows(const QList<Activity> &entries, bool isComplete,
                                      const QSet<QString> &open, Time look)
{
    using Kind = TimelineRow::Kind;
    const SessionTurns read = turnsOf(entries);
    std::vector<TimelineRow> rows;
    qsizetype heading = -1; // the place of the last one
    bool isSeen = false;    // the rest, from here on
    for (size_t i = read.items.size(); i-- > 0;) {
        const SessionTurns::Item &item = read.items[i];
        // It belongs to a turn whose beginning is not loaded yet.
        if (!isComplete && !item.turn && item.moment.kind != ActivityKind::Start &&
            item.moment.kind != ActivityKind::End)
            continue;
        // A turn that went on after the look is new as a whole.
        if (isSet(look) && !isSeen && newestOf(item) <= look) {
            isSeen = true;
            if (!rows.empty()) {
                TimelineRow row;
                row.kind = Kind::Look;
                row.key = u"look"_s;
                rows.push_back(std::move(row));
            }
        }
        if (const QDate day = texts::dayOf(item.time());
            heading < 0 || rows[size_t(heading)].day != day) {
            TimelineRow row;
            row.kind = Kind::Day;
            row.key = u"day:"_s + day.toString(Qt::ISODate);
            row.day = day;
            row.spells = spellsBetween(read.spells, startOf(day), startOf(day.addDays(1)));
            row.isFirst = heading < 0;
            heading = qsizetype(rows.size());
            rows.push_back(std::move(row));
        }
        if (!item.turn) {
            TimelineRow row;
            row.key = u"at:"_s + item.moment.cursor;
            row.entry = item.moment;
            rows.push_back(std::move(row));
            continue;
        }
        const SessionTurn &turn = *item.turn;
        const QString cursor = turn.entries.front().cursor;
        ++rows[size_t(heading)].turns;
        rows[size_t(heading)].waits += turn.waits;
        TimelineRow row;
        row.kind = Kind::Turn;
        row.key = u"turn:"_s + cursor;
        row.turn = turn;
        row.lines = linesOf(turn);
        row.isOpen = row.canOpen() && open.contains(row.key);
        const bool isOpen = row.isOpen;
        rows.push_back(std::move(row));
        if (isOpen)
            std::ranges::move(entryRows(turn), std::back_inserter(rows));
        // Of two turns with nothing between them.
        if (i == 0 || !read.items[i - 1].turn)
            continue;
        const Time rested = read.items[i - 1].turn->end;
        if (turn.start - rested < TimelineModel::kLongRest)
            continue;
        TimelineRow rest;
        rest.kind = Kind::Idle;
        rest.key = u"idle:"_s + cursor;
        rest.seconds = secondsBetween(rested, turn.start);
        rows.push_back(std::move(rest));
    }
    if (heading >= 0)
        rows[size_t(heading)].isPartial = !isComplete;
    return rows;
}

TimelineModel::TimelineModel(CollectorData &data, const QString &session, QObject *parent)
    : RowModelOf(parent),
      m_loader(data, u"/sessions/%1/history"_s.arg(session), QUrlQuery(u"details=1"_s), this)
{
    connect(&m_loader, &ActivityLoader::entriesChanged, this, &TimelineModel::show);
    connect(&m_loader, &ActivityLoader::changed, this, &TimelineModel::changed);
    // A page that only went on with the oldest turn brings no row, and then the view does not ask
    // for the next one.
    connect(&m_loader, &ActivityLoader::moreLoaded, this, [this] {
        if (rowCount() <= m_rowsBefore)
            fetchMore({});
    });
    m_loader.start();
}

void TimelineModel::show()
{
    setRows(timelineRows(m_loader.entries(), m_loader.isComplete(), m_open, m_look));
}

void TimelineModel::setOpen(const QModelIndex &turn, bool isOpen)
{
    const TimelineRow *row = at(turn);
    if (!row || !row->canOpen() || row->isOpen == isOpen)
        return;
    if (isOpen)
        m_open.insert(row->key);
    else
        m_open.remove(row->key);
    show();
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
    case TimelineRow::Kind::Idle:
        return texts::idleFor(row->seconds);
    case TimelineRow::Kind::Look:
        return texts::lookedHere();
    case TimelineRow::Kind::Turn: {
        QStringList parts{texts::clock(row->turn.start) + u' ' +
                          texts::turn(row->turn, currentTime())};
        if (const QString waited = texts::waited(row->turn); !waited.isEmpty())
            parts << waited;
        for (const TimelineLine &line : row->lines)
            parts << line.text;
        return parts.join(", "_L1);
    }
    case TimelineRow::Kind::Entry:
    case TimelineRow::Kind::Moment:
        break;
    }
    const Activity &entry = row->entry;
    return u"%1 %2"_s.arg(texts::clock(entry.time), entry.kind == ActivityKind::State
                                                        ? texts::state(entry)
                                                        : texts::activity(entry));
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
