#include "ui/data/ActivityModel.h"

#include "protocol/NoticeText.h"
#include "ui/data/Texts.h"

#include <QHash>

#include <algorithm>
#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

struct Turn {
    bool isOver = false;       // a later entry says how this spell of work went on
    qint64 workedSeconds = -1; // of the spell that this entry ended
};

// For each entry, newest first, how it belongs to its session's spells of work. A filter can leave
// entries out, so one ends a spell only when it says itself that the session was working.
std::vector<Turn> turnsOf(const QList<Activity> &entries)
{
    struct Spell {
        qsizetype last = 0; // its newest "working" entry
        Time since{};
        Time stuckAt{}; // silence is no work
    };
    std::vector<Turn> turns(size_t(entries.size()));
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
        if (goesOn) {
            turns[size_t(spell->last)].isOver = true;
            if (isSet(spell->stuckAt))
                spell->since += entry.time - std::exchange(spell->stuckAt, kNoTime);
        }
        if (isWorking) {
            if (goesOn)
                spell->last = i;
            else
                spells.insert(entry.sessionId, {i, entry.time, kNoTime});
            continue;
        }
        if (goesOn) {
            turns[size_t(i)].workedSeconds =
                std::chrono::duration_cast<std::chrono::seconds>(entry.time - spell->since).count();
        }
        if (isKnown)
            spells.erase(spell);
    }
    return turns;
}

std::vector<ActivityRow> rowsOf(const QList<Activity> &entries, const std::vector<Turn> &turns,
                                ActivityModel::Shows shows)
{
    std::vector<ActivityRow> rows;
    rows.reserve(size_t(entries.size()) + 8);
    QDate day;
    for (qsizetype i = 0; i < entries.size(); ++i) {
        const Activity &entry = entries.at(i);
        const Turn &turn = turns[size_t(i)];
        // A collector from before notices could be asked for alone gives everything.
        if (turn.isOver ||
            (shows == ActivityModel::Shows::Notices && entry.kind != ActivityKind::Notice))
            continue;
        if (const QDate its = texts::dayOf(entry.time); its != day) {
            day = its;
            rows.push_back({u"day:"_s + day.toString(Qt::ISODate), day, {}, -1});
        }
        rows.push_back({entry.cursor, {}, entry, turn.workedSeconds});
    }
    return rows;
}

QUrlQuery queryFor(ActivityModel::Shows shows)
{
    QUrlQuery query;
    if (shows == ActivityModel::Shows::Notices)
        query.addQueryItem(u"kind"_s, toText(ActivityKind::Notice));
    return query;
}

} // namespace

std::vector<ActivityRow> feedRows(const QList<Activity> &entries, ActivityModel::Shows shows)
{
    return rowsOf(entries, turnsOf(entries), shows);
}

ActivityModel::ActivityModel(CollectorData &data, QObject *parent)
    : ActivityModel(data, Shows::Everything, parent)
{
}

ActivityModel::ActivityModel(CollectorData &data, Shows shows, QObject *parent)
    : RowModelOf(parent), m_shows(shows), m_loader(data, u"/activity"_s, queryFor(shows), this)
{
    connect(&m_loader, &ActivityLoader::entriesChanged, this,
            [this] { setRows(feedRows(m_loader.entries(), m_shows)); });
    connect(&m_loader, &ActivityLoader::changed, this, [this] {
        emit changed();
        // An old collector's page can be without a notice, and what comes after it is not.
        if (m_shows == Shows::Notices && isLoaded() && rowCount() == 0)
            m_loader.loadMore();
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
    if (m_shows == Shows::Notices) {
        const QString text = u"%1 %2, %3"_s.arg(texts::clock(row->entry.time), row->entry.title,
                                                texts::notice(row->entry));
        const QString asked = askedText(row->entry.reason, row->entry.question).simplified();
        const QString about = !asked.isEmpty() ? asked
                              : row->entry.failure
                                  ? failureText(*row->entry.failure, row->entry.time)
                                  : statusReason(row->entry.status);
        return about.isEmpty() ? text : text + u": "_s + about;
    }
    return u"%1 %2, %3 %4"_s.arg(texts::clock(row->entry.time), row->entry.title,
                                 texts::state(row->entry.state), texts::activity(row->entry));
}

bool ActivityModel::canFetchMore(const QModelIndex &parent) const
{
    return !parent.isValid() && m_loader.canLoadMore();
}

void ActivityModel::fetchMore(const QModelIndex &parent)
{
    if (canFetchMore(parent))
        m_loader.loadMore();
}

} // namespace highraven
