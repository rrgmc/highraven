#pragma once

#include "protocol/Activity.h"
#include "ui/data/CollectorData.h"
#include "ui/data/Refresher.h"

#include <QObject>
#include <QPointer>
#include <QUrlQuery>

namespace highraven
{

// The entries of the feed, or of a session's timeline, newest first, as far as they are loaded:
// page by page, and again whenever the collector says that there is something new. The models make
// their rows from them.
class ActivityLoader : public QObject
{
    Q_OBJECT

public:
    // From this path of the collector, with `query` in each request.
    ActivityLoader(CollectorData &data, const QString &path, const QUrlQuery &query,
                   QObject *parent);
    ~ActivityLoader() override;

    // Asks for the first page, once its signals are connected: the answer can come at once.
    void start() { m_refresher.ask(); }
    void setFilter(const SessionFilter &filter);
    // While nobody sees it, it asks for nothing.
    void setActive(bool active) { m_refresher.setActive(active); }

    const QList<Activity> &entries() const { return m_entries; }
    bool isLoaded() const { return m_isLoaded; } // once, so that no entries are known to be none
    bool isComplete() const { return m_more.isEmpty(); } // down to the end
    QString error() const { return m_error; }            // of the last request
    // Where the collector's log begins. Not set when nothing was deleted from it yet.
    Time logStart() const { return m_logStart; }
    // Of a timeline: whether the session is older than that, and how it spent its days.
    bool isStartCut() const { return m_startIsCut; }
    const QList<WorkDay> &days() const { return m_days; }

    bool canLoadMore() const { return !m_more.isEmpty() && !m_wantsMore && m_data.isLive(); }
    // The next page, once the request that runs has ended.
    void loadMore();

    static constexpr int kPageSize = 100;
    static constexpr int kMaxPageSize = 1000;

signals:
    void entriesChanged(); // or are the same again
    void changed();        // anything above; after entriesChanged()
    void moreLoaded();     // what loadMore() asked for is here; after changed()

private:
    void ask(const QString &before, int limit);
    void refresh();
    void askForMore();
    void take(const CollectorClient::Answer &answer, bool isMore);

    CollectorData &m_data;
    const QString m_path;
    const QUrlQuery m_query;
    SessionFilter m_filter;
    Refresher m_refresher;
    QPointer<PinnedReply> m_reply;
    QList<Activity> m_entries;
    QString m_more; // where the next page begins
    Time m_logStart{};
    QList<WorkDay> m_days;
    QString m_error;
    bool m_startIsCut = false;
    bool m_isLoaded = false;
    bool m_wantsMore = false;
};

} // namespace highraven
