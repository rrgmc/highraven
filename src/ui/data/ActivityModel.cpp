#include "ui/data/ActivityModel.h"

#include "protocol/NoticeText.h"
#include "ui/data/TellingEntries.h"
#include "ui/data/Texts.h"

#include <QHash>

#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

bool isFinish(const Activity &entry)
{
    return entry.kind == ActivityKind::State && entry.state == SessionState::Finished;
}

// For each entry, newest first, how long the session had worked until this entry ended that, or -1.
// A filter can leave entries out, so one ends a spell of work only when it says itself that the
// session was working.
std::vector<qint64> workedBefore(const QList<Activity> &entries)
{
    struct Spell {
        Time since{};
        Time stuckAt{}; // silence is no work
    };
    std::vector<qint64> worked(size_t(entries.size()), -1);
    QHash<QString, Spell> spells;
    for (qsizetype i = entries.size() - 1; i >= 0; --i) {
        const Activity &entry = entries[i];
        const auto spell = spells.find(entry.sessionId);
        const bool isKnown = spell != spells.end();
        if (entry.kind == ActivityKind::Stuck && isKnown)
            spell->stuckAt = entry.time;
        if (entry.kind != ActivityKind::State && entry.kind != ActivityKind::Start &&
            entry.kind != ActivityKind::End)
            continue;
        const bool isWorking =
            entry.kind == ActivityKind::State && entry.state == SessionState::Working;
        const bool goesOn =
            isKnown && (entry.kind == ActivityKind::End || entry.from == SessionState::Working);
        if (goesOn && isSet(spell->stuckAt))
            spell->since += entry.time - std::exchange(spell->stuckAt, kNoTime);
        if (isWorking) {
            if (!goesOn)
                spells.insert(entry.sessionId, {entry.time, kNoTime});
            continue;
        }
        if (goesOn) {
            worked[size_t(i)] =
                std::chrono::duration_cast<std::chrono::seconds>(entry.time - spell->since).count();
        }
        if (isKnown)
            spells.erase(spell);
    }
    return worked;
}

// Whether the feed has it: that a session opened or closed says nothing of its work.
bool isInFeed(const Activity &entry, const Telling &telling)
{
    return isFinish(entry) ||
           (telling.isTold && entry.kind != ActivityKind::Start &&
            entry.kind != ActivityKind::End && entry.kind != ActivityKind::Compact);
}

// Adds rows, below the heading of the day of each.
class Rows
{
public:
    ActivityRow &add(const Activity &entry)
    {
        if (const QDate its = texts::dayOf(entry.time); its != m_day) {
            m_day = its;
            ActivityRow heading;
            heading.key = u"day:"_s + m_day.toString(Qt::ISODate);
            heading.day = m_day;
            m_rows.push_back(std::move(heading));
        }
        ActivityRow row;
        row.key = entry.cursor;
        row.entry = entry;
        m_rows.push_back(std::move(row));
        return m_rows.back();
    }
    size_t size() const { return m_rows.size(); }
    ActivityRow &operator[](size_t place) { return m_rows[place]; }
    std::vector<ActivityRow> take() { return std::move(m_rows); }

private:
    std::vector<ActivityRow> m_rows;
    QDate m_day;
};

QUrlQuery queryFor(ActivityModel::Shows shows)
{
    QUrlQuery query;
    if (shows == ActivityModel::Shows::Notices)
        query.addQueryItem(u"kind"_s, toText(ActivityKind::Notice));
    else // an older collector does not know it, and leaves the details out
        query.addQueryItem(u"details"_s, u"1"_s);
    return query;
}

} // namespace

std::vector<ActivityRow> feedRows(const QList<Activity> &entries)
{
    const std::vector<Telling> told = tellingOf(entries);
    const std::vector<qint64> worked = workedBefore(entries);
    Rows rows;
    QHash<QString, size_t> newer; // of each session, the row of what it did next
    for (size_t i = 0; i < told.size(); ++i) {
        const Activity &entry = entries.at(qsizetype(i));
        if (!isInFeed(entry, told[i]))
            continue;
        // The same again, with nothing else of the session in between, is one row on each day.
        if (const auto next = newer.constFind(entry.sessionId); next != newer.cend()) {
            ActivityRow &row = rows[*next];
            if (texts::dayOf(row.entry.time) == texts::dayOf(entry.time)) {
                if (isFinish(row.entry) && isFinish(entry)) {
                    ++row.times;
                    continue;
                }
                if (row.entry.kind == ActivityKind::Steps && entry.kind == ActivityKind::Steps) {
                    row.entry.steps = entry.steps + row.entry.steps;
                    continue;
                }
            }
        }
        ActivityRow &row = rows.add(entry);
        row.workedSeconds = isFinish(entry) ? worked[i] : -1;
        row.waitedSeconds = told[i].waitedSeconds;
        newer.insert(entry.sessionId, rows.size() - 1);
    }
    return rows.take();
}

std::vector<ActivityRow> noticeRows(const QList<Activity> &entries)
{
    Rows rows;
    for (const Activity &entry : entries)
        rows.add(entry);
    return rows.take();
}

QString feedText(const ActivityRow &row)
{
    const Activity &entry = row.entry;
    const bool isWait = entry.kind == ActivityKind::Need || entry.kind == ActivityKind::State;
    if (isWait && row.waitedSeconds >= 0)
        return ActivityModel::tr("Waited %1").arg(texts::silence(row.waitedSeconds));
    switch (entry.kind) {
    case ActivityKind::Need:
        if (entry.failure)
            return texts::state(SessionState::Error);
        if (entry.isInferred)
            return texts::state(entry); // may need me
        return entry.reason == QLatin1String(kReasonApproval)
                   ? ActivityModel::tr("Needs approval")
                   : texts::state(SessionState::NeedsInput);
    case ActivityKind::Steps:
        return entry.steps.size() == 1
                   ? ActivityModel::tr("Finished a step")
                   : ActivityModel::tr("Finished %1 steps").arg(entry.steps.size());
    case ActivityKind::Notice:
        return texts::notice(entry);
    case ActivityKind::State:
        if (row.times > 1)
            return ActivityModel::tr("Finished %1 times").arg(row.times);
        return row.workedSeconds < 0
                   ? texts::state(entry)
                   : ActivityModel::tr("%1 after %2")
                         .arg(texts::state(entry), texts::silence(row.workedSeconds));
    default:
        return texts::activity(entry);
    }
}

QString longTextOf(const Activity &entry)
{
    if (!entry.summary.isEmpty())
        return entry.summary;
    if (entry.kind == ActivityKind::Steps)
        return entry.steps.join(", "_L1);
    if (const QString asked = askedText(entry.reason, entry.question); !asked.isEmpty())
        return asked;
    if (entry.kind == ActivityKind::Need && !entry.tool.isEmpty())
        return texts::activity(entry);
    return entry.failure ? failureText(*entry.failure, entry.time) : statusReason(entry.status);
}

ActivityModel::ActivityModel(CollectorData &data, QObject *parent)
    : ActivityModel(data, Shows::Everything, parent)
{
}

ActivityModel::ActivityModel(CollectorData &data, Shows shows, QObject *parent)
    : RowModelOf(parent), m_shows(shows), m_loader(data, u"/activity"_s, queryFor(shows), this)
{
    connect(&m_loader, &ActivityLoader::entriesChanged, this, [this] {
        setRows(m_shows == Shows::Notices ? noticeRows(m_loader.entries())
                                          : feedRows(m_loader.entries()));
    });
    connect(&m_loader, &ActivityLoader::changed, this, [this] {
        emit changed();
        // A page can have only what is not shown, and what comes after it is not.
        if (isLoaded() && rowCount() == 0)
            m_loader.loadMore();
    });
    // The view asks for the next page only when there is a new row.
    connect(&m_loader, &ActivityLoader::moreLoaded, this, [this] {
        if (rowCount() <= m_rowsBefore)
            fetchMore({});
    });
    m_loader.start();
}

QVariant ActivityModel::data(const QModelIndex &index, int role) const
{
    const ActivityRow *row = at(index);
    if (!row || (role != Qt::DisplayRole && role != Qt::AccessibleTextRole))
        return {};
    if (row->isDay())
        return texts::day(row->day, texts::dayOf(currentTime()));
    const Activity &entry = row->entry;
    const bool isNotice = m_shows == Shows::Notices;
    const QString text = u"%1 %2, %3"_s.arg(
        isNotice ? texts::noticeTime(entry.time, currentTime()) : texts::clock(entry.time),
        entry.title, isNotice ? texts::notice(entry) : feedText(*row));
    const QString about = longTextOf(entry).simplified();
    return about.isEmpty() ? text : text + u": "_s + about;
}

bool ActivityModel::canFetchMore(const QModelIndex &parent) const
{
    return !parent.isValid() && m_loader.canLoadMore();
}

void ActivityModel::fetchMore(const QModelIndex &parent)
{
    if (!canFetchMore(parent))
        return;
    m_rowsBefore = rowCount();
    m_loader.loadMore();
}

} // namespace highraven
