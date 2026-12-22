#pragma once

#include "protocol/Activity.h"
#include "protocol/SessionFilter.h"
#include "ui/data/CollectorData.h"
#include "ui/data/Refresher.h"
#include "ui/data/RowModel.h"

#include <QDate>

#include <vector>

namespace highraven
{

// A line of a feed: a day's heading, or something that happened.
struct ActivityRow {
    QString key;
    QDate day; // set for a heading
    Activity entry;
    // How long the session had worked until this entry ended that; -1 when not known.
    qint64 workedSeconds = -1;

    bool isDay() const { return day.isValid(); }
    bool operator==(const ActivityRow &) const = default;
};

// The activity feed, or the timeline of one session, newest first. The feed has one line for a
// turn: that a session began to work goes away once an entry says what became of it. It is loaded
// in pages as the view comes to the end, and the collector applies the filter.
class ActivityModel : public RowModelOf<ActivityRow>
{
    Q_OBJECT

public:
    enum class Shows { Everything, Notices };

    // The feed of all sessions, or only the notices in it.
    explicit ActivityModel(CollectorData &data, QObject *parent = nullptr);
    ActivityModel(CollectorData &data, Shows shows, QObject *parent = nullptr);
    // The timeline of one.
    ActivityModel(CollectorData &data, const QString &session, QObject *parent = nullptr);
    ~ActivityModel() override;

    Shows shows() const { return m_shows; }
    void setFilter(const SessionFilter &filter);
    // While nobody sees it, it asks for nothing.
    void setActive(bool active) { m_refresher.setActive(active); }

    bool isLoaded() const { return m_isLoaded; } // once, so that an empty feed is known to be empty
    bool isComplete() const { return m_more.isEmpty(); } // down to the end
    QString error() const { return m_error; }            // of the last request
    // Where the collector's log begins. Not set when nothing was deleted from it yet.
    Time logStart() const { return m_logStart; }
    // Of a timeline: whether the session is older than that, and how it spent its days.
    bool isStartCut() const { return m_startIsCut; }
    const QList<WorkDay> &days() const { return m_days; }

    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    bool canFetchMore(const QModelIndex &parent) const override;
    void fetchMore(const QModelIndex &parent) override;

    static constexpr int kPageSize = 100;
    static constexpr int kMaxPageSize = 1000;

signals:
    void changed(); // anything above

private:
    ActivityModel(CollectorData &data, const QString &session, Shows shows, QObject *parent);
    void ask(const QString &before, int limit);
    void refresh();
    void loadMore();
    void take(const CollectorClient::Answer &answer, bool isMore);
    void show();

    CollectorData &m_data;
    const QString m_session;
    const Shows m_shows;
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
    bool m_wantsMore = false; // once the request that runs has ended
};

// The lines of the feed for these entries, newest first (tests/cases/feed.json).
std::vector<ActivityRow> feedRows(const QList<Activity> &entries, ActivityModel::Shows shows);

} // namespace highraven
