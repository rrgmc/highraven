#pragma once

#include "ui/data/ActivityLoader.h"
#include "ui/data/RowModel.h"
#include "ui/data/SessionTurns.h"

#include <QDate>

#include <vector>

namespace highraven
{

struct TimelineRow {
    enum class Kind {
        Day,   // its heading, with how the session spent it
        Entry, // something that happened
        Look,  // all above it is new since I last looked
    };

    Kind kind = Kind::Entry;
    QString key;
    // Of a day
    QDate day;
    std::vector<Spell> spells;
    int turns = 0;
    int waits = 0;
    bool isPartial = false; // more of it can be loaded
    bool isFirst = false;   // the newest one explains the colors
    // Of an entry. Steps that were finished one after the other are one.
    Activity entry;
    qint64 waitedSeconds = -1; // as Telling has it

    bool operator==(const TimelineRow &) const = default;
};

// The timeline of a session, newest first: what happened, without the plain changes of state. It is
// loaded in pages as the view comes to the end.
class TimelineModel : public RowModelOf<TimelineRow>
{
    Q_OBJECT

public:
    TimelineModel(CollectorData &data, const QString &session, QObject *parent = nullptr);

    const ActivityLoader &loader() const { return m_loader; }

    // Whether the end of it is in sight, or nearly. Only a view as high as all its rows has to
    // tell: such a view would load all pages at once, as its last row is always inside of it.
    void setNearEnd(bool isNear) { m_isNearEnd = isNear; }
    // How far I had seen the session. Not set when I never looked.
    void setLook(Time look);

    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    bool canFetchMore(const QModelIndex &parent) const override;
    void fetchMore(const QModelIndex &parent) override;

    // A longer rest is cut out of the strip of a day.
    static constexpr std::chrono::minutes kLongRest{5};

signals:
    void changed(); // anything of loader()

private:
    void show();

    ActivityLoader m_loader;
    bool m_isNearEnd = true;
    Time m_look{};
    int m_rowsBefore = 0; // the page that was asked for last
};

// The rows of these entries, newest first, with a line above what I had seen by `look`.
std::vector<TimelineRow> timelineRows(const QList<Activity> &entries, bool isComplete,
                                      Time look = {});
// What the row of an entry says.
QString timelineText(const Activity &entry);

} // namespace highraven
