#include "ui/data/ActivityModel.h"

#include "protocol/NoticeText.h"
#include "ui/data/Texts.h"

#include <QJsonDocument>

#include <algorithm>
#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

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
    std::vector<ActivityRow> rows;
    rows.reserve(size_t(m_entries.size()) + 8);
    QDate day;
    for (const Activity &entry : std::as_const(m_entries)) {
        // A collector from before notices could be asked for alone gives everything.
        if (m_shows == Shows::Notices && entry.kind != ActivityKind::Notice)
            continue;
        if (const QDate its = texts::dayOf(entry.time); its != day) {
            day = its;
            rows.push_back({u"day:"_s + day.toString(Qt::ISODate), day, {}});
        }
        rows.push_back({entry.cursor, {}, entry});
    }
    setRows(std::move(rows));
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
        const QString about = row->entry.question.isEmpty() ? statusReason(row->entry.status)
                                                            : row->entry.question.simplified();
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
