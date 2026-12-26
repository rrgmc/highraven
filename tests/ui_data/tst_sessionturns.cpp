// What the shared cases of timeline.json, which tst_viewcases runs, do not say of a timeline.
#include "ui/data/TimelineModel.h"

#include <QTest>

using namespace highraven;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

using State = SessionState;

namespace
{

// By the clock of this computer, as the days are.
const Time kNoon{
    std::chrono::milliseconds(QDateTime(QDate(2026, 12, 18), QTime(12, 0)).toMSecsSinceEpoch())};

// The entries of one session, told from the oldest, and given from the newest as the collector
// does.
class Told
{
public:
    Activity &add(Time time, ActivityKind kind)
    {
        Activity entry;
        entry.cursor = QString::number(m_entries.size());
        entry.time = time;
        entry.kind = kind;
        entry.state = m_state;
        m_entries.prepend(entry);
        return m_entries.first();
    }
    Activity &state(Time time, State state)
    {
        Activity &entry = add(time, ActivityKind::State);
        entry.from = m_state;
        entry.state = m_state = state;
        return entry;
    }
    void prompt(Time time) { state(time, State::Working).isMyPrompt = true; }

    const QList<Activity> &entries() const { return m_entries; }

private:
    State m_state = State::Idle;
    QList<Activity> m_entries;
};

} // namespace

class SessionTurnsTest : public QObject
{
    Q_OBJECT

private slots:
    void spellsOfADay()
    {
        const std::vector<Spell> spells{{kNoon - 48h, kNoon - 47h, Spent::Working},
                                        {kNoon - 47h, kNoon, Spent::Idle},
                                        {kNoon, kNoon + 1h, Spent::Working},
                                        {kNoon + 1h, kNoon + 2h, Spent::Waiting},
                                        {kNoon + 2h, kNoTime, Spent::Idle}};
        const std::vector<Spell> day = spellsBetween(spells, kNoon - 12h, kNoon + 12h);
        QCOMPARE(day.size(), size_t(2));
        QVERIFY(day[0] == spells[2] && day[1] == spells[3]);
        QVERIFY(spellsBetween(spells, kNoon - 36h, kNoon - 12h).empty());
        // Cut at both ends.
        const std::vector<Spell> cut = spellsBetween(spells, kNoon + 30min, kNoon + 90min);
        QVERIFY(cut[0].from == kNoon + 30min && cut[1].to == kNoon + 90min);
    }

    void firstAndLastRows()
    {
        using Kind = TimelineRow::Kind;
        Told told;
        for (const Time day : {kNoon - 24h, kNoon}) {
            told.prompt(day);
            told.state(day + 1min, State::NeedsInput);
            told.state(day + 2min, State::Finished);
        }
        const auto kindsOf = [](const std::vector<TimelineRow> &rows) {
            std::vector<Kind> kinds;
            for (const TimelineRow &row : rows)
                kinds.push_back(row.kind);
            return kinds;
        };
        // More of the oldest day may come.
        std::vector<TimelineRow> rows = timelineRows(told.entries(), false, {});
        QVERIFY(kindsOf(rows) ==
                (std::vector{Kind::Day, Kind::Turn, Kind::Idle, Kind::Day, Kind::Turn}));
        QVERIFY(rows[0].isFirst && !rows[3].isFirst);
        QVERIFY(!rows[0].isPartial && rows[3].isPartial);

        rows = timelineRows(told.entries(), true, {rows[1].key});
        QCOMPARE(rows[2].kind, Kind::Entry);
        QVERIFY(rows[2].isFirst && !rows[2].isLast);
        QCOMPARE(rows[3].kind, Kind::Entry);
        QVERIFY(!rows[3].isFirst && rows[3].isLast);
    }

    void saysWhatItLeavesOut()
    {
        Told told;
        told.prompt(kNoon);
        for (int i = 1; i <= TimelineModel::kMostLines; ++i)
            told.add(kNoon, ActivityKind::Tag).tag = u"v%1"_s.arg(i);
        told.add(kNoon, ActivityKind::Compact);
        const TimelineLine last = timelineRows(told.entries(), true, {})[1].lines.back();
        QCOMPARE(last.kind, TimelineLine::Kind::More);
        QCOMPARE(last.toolTip.split(u'\n').size(), 2);
        QVERIFY(last.toolTip.endsWith(u"The context was compacted"_s));
    }
};

QTEST_GUILESS_MAIN(SessionTurnsTest)
#include "tst_sessionturns.moc"
