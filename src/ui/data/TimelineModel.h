#pragma once

#include "ui/data/ActivityLoader.h"
#include "ui/data/RowModel.h"
#include "ui/data/SessionTurns.h"

#include <QDate>
#include <QSet>
#include <QUrl>

#include <vector>

namespace highraven
{

// Something that happened in a turn, in a line under it.
struct TimelineLine {
    enum class Kind { Summary, Failure, Steps, Pull, Tag, Need, Notice, Compact, More };

    Kind kind = Kind::Summary;
    QString text;
    QString toolTip;
    QUrl link;

    bool operator==(const TimelineLine &) const = default;
};

struct TimelineRow {
    enum class Kind {
        Day,    // its heading, with how the session spent it
        Turn,   // one turn, with what happened in it
        Entry,  // one entry of the turn above, which is open
        Idle,   // a long rest between two turns
        Moment, // something outside of any turn: a start, an end
        Look,   // all above it is new since I last looked
    };

    Kind kind = Kind::Moment;
    QString key;
    // Of a day
    QDate day;
    std::vector<Spell> spells;
    int turns = 0;
    int waits = 0;
    bool isPartial = false; // more of it can be loaded
    // Of a turn
    SessionTurn turn;
    std::vector<TimelineLine> lines;
    bool isOpen = false;
    // Of an entry or a moment
    Activity entry;
    // Of the entries of its turn, or of the days: the newest one explains the colors.
    bool isFirst = false;
    bool isLast = false;
    // How long the entry's state, or the rest, lasted; -1 when that is not known or not over.
    qint64 seconds = -1;

    bool canOpen() const { return kind == Kind::Turn && turn.entries.size() > 1; }
    bool operator==(const TimelineRow &) const = default;
};

// The timeline of a session, newest first: a row for each turn, which opens into its entries. It is
// loaded in pages as the view comes to the end.
class TimelineModel : public RowModelOf<TimelineRow>
{
    Q_OBJECT

public:
    TimelineModel(CollectorData &data, const QString &session, QObject *parent = nullptr);

    const ActivityLoader &loader() const { return m_loader; }

    void setOpen(const QModelIndex &turn, bool isOpen);
    // Whether the end of it is in sight, or nearly. Only a view as high as all its rows has to
    // tell: such a view would load all pages at once, as its last row is always inside of it.
    void setNearEnd(bool isNear) { m_isNearEnd = isNear; }
    // How far I had seen the session. Not set when I never looked.
    void setLook(Time look);

    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    bool canFetchMore(const QModelIndex &parent) const override;
    void fetchMore(const QModelIndex &parent) override;

    // A shorter rest shows only as the time between two turns.
    static constexpr std::chrono::minutes kLongRest{5};
    static constexpr int kMostLines = 6; // under a turn

signals:
    void changed(); // anything of loader()

private:
    void show();

    ActivityLoader m_loader;
    QSet<QString> m_open; // the keys of the turns
    bool m_isNearEnd = true;
    Time m_look{};
    int m_rowsBefore = 0; // the page that was asked for last
};

// The rows of these entries, newest first, with a line above what I had seen by `look`.
std::vector<TimelineRow> timelineRows(const QList<Activity> &entries, bool isComplete,
                                      const QSet<QString> &open, Time look = {});
// What happened in a turn, the most telling first.
std::vector<TimelineLine> linesOf(const SessionTurn &turn);

} // namespace highraven
