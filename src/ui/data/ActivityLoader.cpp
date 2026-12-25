#include "ui/data/ActivityLoader.h"

#include <QJsonDocument>

#include <algorithm>
#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

ActivityLoader::ActivityLoader(CollectorData &data, const QString &path, const QUrlQuery &query,
                               QObject *parent)
    : QObject(parent),
      m_data(data),
      m_path(path),
      m_query(query),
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
            emit entriesChanged();
        }
        CollectorClient::cancel(std::exchange(m_reply, nullptr));
        m_refresher.askNow();
    });
}

ActivityLoader::~ActivityLoader()
{
    CollectorClient::cancel(m_reply);
}

void ActivityLoader::setFilter(const SessionFilter &filter)
{
    if (filter == m_filter)
        return;
    m_filter = filter;
    CollectorClient::cancel(std::exchange(m_reply, nullptr));
    m_wantsMore = false;
    // What the old one showed stays until the answer is here.
    m_refresher.askNow();
}

void ActivityLoader::ask(const QString &before, int limit)
{
    QUrlQuery query = m_query;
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
    m_reply = m_data.client().get(
        m_path, query, this,
        [this, isMore = !before.isEmpty()](const auto &answer) { take(answer, isMore); });
}

void ActivityLoader::refresh()
{
    if (!m_data.isLive()) {
        m_refresher.done(); // it is asked for again once there is a connection
        return;
    }
    // Late events change what is there already, so everything down to here is asked for again.
    ask({}, std::clamp(int(m_entries.size()), kPageSize, kMaxPageSize));
}

void ActivityLoader::loadMore()
{
    m_wantsMore = true;
    askForMore();
}

void ActivityLoader::askForMore()
{
    if (m_reply || m_more.isEmpty() || !m_data.isLive())
        return;
    m_wantsMore = false;
    ask(m_more, kPageSize);
}

void ActivityLoader::take(const CollectorClient::Answer &answer, bool isMore)
{
    m_reply = nullptr;
    m_error = answer.error;
    if (answer.ok()) {
        // The feed has no days, and never says that a start is cut.
        const SessionHistory history = SessionHistory::fromJson(answer.json);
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
        emit entriesChanged();
    }
    emit changed();
    if (!isMore)
        m_refresher.done();
    if (m_wantsMore)
        askForMore();
    else if (isMore && answer.ok())
        emit moreLoaded();
}

} // namespace highraven
