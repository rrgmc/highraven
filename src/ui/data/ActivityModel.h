#pragma once

#include "protocol/Activity.h"
#include "ui/data/ActivityLoader.h"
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
    qint64 waitedSeconds = -1; // as Telling has it
    int times = 1;             // how often the session finished, with nothing else in between

    bool isDay() const { return day.isValid(); }
    bool operator==(const ActivityRow &) const = default;
};

// The activity feed, newest first: what sessions asked, finished and brought about, without the
// plain changes of state. It is loaded in pages as the view comes to the end, and the collector
// applies the filter.
class ActivityModel : public RowModelOf<ActivityRow>
{
    Q_OBJECT

public:
    enum class Shows { Everything, Notices };

    // The feed of all sessions, or only the notices in it.
    explicit ActivityModel(CollectorData &data, QObject *parent = nullptr);
    ActivityModel(CollectorData &data, Shows shows, QObject *parent = nullptr);

    Shows shows() const { return m_shows; }
    void setFilter(const SessionFilter &filter) { m_loader.setFilter(filter); }
    // While nobody sees it, it asks for nothing.
    void setActive(bool active) { m_loader.setActive(active); }

    bool isLoaded() const { return m_loader.isLoaded(); }
    bool isComplete() const { return m_loader.isComplete(); }
    QString error() const { return m_loader.error(); }
    Time logStart() const { return m_loader.logStart(); }

    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    bool canFetchMore(const QModelIndex &parent) const override;
    void fetchMore(const QModelIndex &parent) override;

signals:
    void changed(); // anything above

private:
    const Shows m_shows;
    ActivityLoader m_loader;
    int m_rowsBefore = 0; // the page that was asked for last
};

// The lines of the feed for these entries, newest first (tests/cases/feed.json).
std::vector<ActivityRow> feedRows(const QList<Activity> &entries);
// Of these notices: each one, under its day.
std::vector<ActivityRow> noticeRows(const QList<Activity> &entries);
// What a line of the feed says beside its title: "Finished after 2 min".
QString feedText(const ActivityRow &row);
// The line of its own under an entry, or nothing: a summary, a question, why something failed.
QString longTextOf(const Activity &entry);

} // namespace highraven
