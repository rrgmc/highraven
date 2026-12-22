#pragma once

#include "protocol/Hours.h"
#include "protocol/SessionFilter.h"
#include "ui/data/CollectorData.h"
#include "ui/data/Refresher.h"
#include "ui/data/RowModel.h"

#include <QDate>

#include <optional>
#include <vector>

namespace highraven
{

// A line of the hours: the heading of an hour, or a session that it lists.
struct HourRow {
    QString key;
    bool isHeading = false;

    // Of a heading.
    Time start{};
    Time end{};
    bool isCurrent = false;
    int needsInput = 0;
    int stuck = 0;
    int ended = 0;

    qint64 workedSeconds = 0;  // of the hour, or of the session in it
    qint64 countedSeconds = 0; // the same, of what the panel counts

    // Of a session.
    QString sessionId;
    QString title;
    QString project;
    QString machine;
    QString summary;
    std::optional<SessionState> state; // at the end of the hour, when its summary changed in it
    bool isStuck = false;
    WorkTimes times; // all of them, whatever is counted

    bool operator==(const HourRow &) const = default;
};

// What a day shows: each hour with its sessions under it, and the time of all of them.
struct HourRows {
    std::vector<HourRow> rows;
    qint64 countedSeconds = 0;
};
HourRows rowsOf(const HoursDay &day);

// A day's hours, newest first: each with its digest and its working time (docs/collector.md, "Hours
// and the digest").
class HoursModel : public RowModelOf<HourRow>
{
    Q_OBJECT

public:
    explicit HoursModel(CollectorData &data, QObject *parent = nullptr);
    ~HoursModel() override;

    void setFilter(const SessionFilter &filter);
    // What counts as time, and which sessions an hour lists.
    void setCount(const HoursCount &count);
    const HoursCount &count() const { return m_count; }
    // An invalid day is today, and goes on to the next one at midnight.
    void setDay(QDate day);
    void setActive(bool active) { m_refresher.setActive(active); }

    QDate day() const { return m_shownDay; } // that is shown
    bool isToday() const { return !m_day.isValid(); }
    QDate today() const { return m_today; }             // by the collector's clock
    QDate firstDay() const { return m_firstDay; }       // that it still knows something of
    qint64 countedSeconds() const { return m_counted; } // of the day, as count() says
    bool isLoaded() const { return m_isLoaded; }
    QString error() const { return m_error; }

    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;

signals:
    void changed(); // anything above

private:
    void askAgain();
    void refresh();
    void show(const HoursDay &day);

    CollectorData &m_data;
    SessionFilter m_filter;
    HoursCount m_count;
    Refresher m_refresher;
    QPointer<PinnedReply> m_reply;
    QDate m_day;
    QDate m_shownDay;
    QDate m_today;
    QDate m_firstDay;
    qint64 m_counted = 0;
    QString m_error;
    bool m_isLoaded = false;
};

} // namespace highraven
