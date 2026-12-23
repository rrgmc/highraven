#include "ui/data/ActivityModel.h"

#include "protocol/NoticeText.h"
#include "ui/data/Texts.h"

#include <QHash>
#include <QJsonDocument>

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

} // namespace

std::vector<ActivityRow> feedRows(const QList<Activity> &entries, ActivityModel::Shows shows)
{
    return rowsOf(entries, turnsOf(entries), shows);
}

ActivityModel::ActivityModel(CollectorData &data, QObject *parent)
    : ActivityModel(data, QString(), Shows::Everything, parent)
{
}

ActivityModel::ActivityModel(CollectorData &data, Shows shows, QObject *parent)
    : ActivityModel(data, QString(), shows, parent)
{
}

ActivityModel::ActivityModel(CollectorData &data, const QString &session, QObject *parent)
    : ActivityModel(data, session, Shows::Everything, parent)
{
}

ActivityModel::ActivityModel(CollectorData &data, const QString &session, Shows shows,
                             QObject *parent)
    : RowModelOf(parent),
      m_data(data),
      m_session(session),
      m_shows(shows),
      m_refresher([this] { refresh(); }, this)
{
    connect(&data, &CollectorData::activityChanged, &m_refresher, &Refresher::ask);
    connect(&data, &CollectorData::reloaded, this, [this] {
        if (!m_data.isLoaded()) { // another collector, with a feed of its own
            m_entries.clear();
            m_more.clear();
            m_days.clear();
            m_logStart = kNoTime;
            m_startIsCut = m_isLoaded = false;
            m_error.clear();
            show();
        }
        CollectorClient::cancel(std::exchange(m_reply, nullptr));
        m_refresher.askNow();
    });
    m_refresher.ask();
}

ActivityModel::~ActivityModel()
{
    CollectorClient::cancel(m_reply);
}

void ActivityModel::setFilter(const SessionFilter &filter)
{
    if (filter == m_filter)
        return;
    m_filter = filter;
    CollectorClient::cancel(std::exchange(m_reply, nullptr));
    m_wantsMore = false;
    // What the old one showed stays until the answer is here.
    m_refresher.askNow();
}

void ActivityModel::ask(const QString &before, int limit)
{
    QUrlQuery query;
    query.addQueryItem(u"limit"_s, QString::number(limit));
    const auto add = [&query](const QString &key, const QString &value) {
        query.addQueryItem(key, QString::fromLatin1(QUrl::toPercentEncoding(value)));
    };
    if (!before.isEmpty())
        add(u"before"_s, before);
    if (!m_filter.isEmpty()) {
        add(u"filter"_s,
            QString::fromUtf8(QJsonDocument(m_filter.toJson()).toJson(QJsonDocument::Compact)));
    }
    if (m_shows == Shows::Notices)
        add(u"kind"_s, toText(ActivityKind::Notice));
    const QString path =
        m_session.isEmpty() ? u"/activity"_s : u"/sessions/%1/history"_s.arg(m_session);
    m_reply = m_data.client().get(
        path, query, this,
        [this, isMore = !before.isEmpty()](const auto &answer) { take(answer, isMore); });
}

void ActivityModel::refresh()
{
    if (!m_data.isLive()) {
        m_refresher.done(); // it is asked for again once there is a connection
        return;
    }
    // Late events change what is there already, so everything down to here is asked for again.
    ask({}, std::clamp(int(m_entries.size()), kPageSize, kMaxPageSize));
}

void ActivityModel::loadMore()
{
    if (m_reply || m_more.isEmpty() || !m_data.isLive())
        return;
    m_wantsMore = false;
    ask(m_more, kPageSize);
}

void ActivityModel::take(const CollectorClient::Answer &answer, bool isMore)
{
    m_reply = nullptr;
    m_error = answer.error;
    if (answer.ok()) {
        const SessionHistory history =
            m_session.isEmpty() ? SessionHistory{ActivityPage::fromJson(answer.json), false, {}}
                                : SessionHistory::fromJson(answer.json);
        const ActivityPage &page = history.page;
        if (isMore) {
            m_entries += page.entries;
            m_more = page.more;
        } else {
            // Keep what lies beyond the page, when it is known how the two go together.
            QList<Activity> older;
            if (!page.more.isEmpty() && !page.entries.isEmpty()) {
                const auto last =
                    std::ranges::find(m_entries, page.entries.last().cursor, &Activity::cursor);
                if (last != m_entries.end())
                    older = QList<Activity>(last + 1, m_entries.end());
            }
            m_entries = page.entries + older;
            if (older.isEmpty())
                m_more = page.more;
        }
        m_logStart = page.logStart;
        m_startIsCut = history.startIsCut;
        m_days = history.days;
        m_isLoaded = true;
        show();
    }
    emit changed();
    if (!isMore)
        m_refresher.done();
    // An old collector's page can be without a notice, and what comes after it is not.
    if (m_wantsMore || (m_shows == Shows::Notices && m_isLoaded && rowCount() == 0))
        loadMore();
}

void ActivityModel::show()
{
    // A timeline has room for every entry.
    setRows(m_session.isEmpty()
                ? feedRows(m_entries, m_shows)
                : rowsOf(m_entries, std::vector<Turn>(size_t(m_entries.size())), m_shows));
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
    return !parent.isValid() && !m_more.isEmpty() && !m_wantsMore && m_data.isLive();
}

void ActivityModel::fetchMore(const QModelIndex &parent)
{
    if (!canFetchMore(parent))
        return;
    m_wantsMore = true;
    loadMore();
}

} // namespace highraven
