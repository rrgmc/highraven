#include "ui/data/Texts.h"
#include "ui/data/TimelineModel.h"

#include <QTest>

#include <algorithm>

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
    void ask(Time time, const QString &question)
    {
        state(time, State::NeedsInput);
        add(time, ActivityKind::Need).question = question;
    }

    const QList<Activity> &entries() const { return m_entries; }
    std::vector<SessionTurn> turns() const
    {
        std::vector<SessionTurn> turns;
        for (const SessionTurns::Item &item : turnsOf(m_entries).items) {
            if (item.turn)
                turns.push_back(*item.turn);
        }
        return turns;
    }

    State m_state = State::Idle;

private:
    QList<Activity> m_entries;
};

QStringList textsOf(const std::vector<TimelineLine> &lines)
{
    QStringList texts;
    for (const TimelineLine &line : lines)
        texts << line.text;
    return texts;
}

} // namespace

class SessionTurnsTest : public QObject
{
    Q_OBJECT

private slots:
    void aTurnGoesFromThePromptToTheRest()
    {
        Told told;
        told.prompt(kNoon);
        told.ask(kNoon + 21s, u"Which?"_s);
        told.state(kNoon + 43s, State::Working);
        told.state(kNoon + 45s, State::Finished);
        told.add(kNoon + 46s, ActivityKind::Summary).summary =
            u"Added a cart"_s; // of the same turn
        told.prompt(kNoon + 53s);
        const std::vector<SessionTurn> turns = told.turns();
        QCOMPARE(turns.size(), size_t(2));
        QVERIFY(turns[0].start == kNoon && turns[0].end == kNoon + 45s);
        QCOMPARE(turns[0].workedSeconds, 23);
        QCOMPARE(turns[0].waitedSeconds, 22);
        QCOMPARE(turns[0].waits, 1);
        QVERIFY(!turns[0].goesOn() && !turns[0].isCut);
        QCOMPARE(turns[0].entries.size(), size_t(5));
        QVERIFY(turns[1].goesOn());
        QCOMPARE(turns[1].spent, Spent::Working);
        QCOMPARE(texts::turn(turns[0], kNoon), u"Worked 23 s"_s);
        QCOMPARE(texts::waited(turns[0]), u"waited 22 s"_s);
        QCOMPARE(texts::turn(turns[1], kNoon + 60s), u"Working"_s);
        QCOMPARE(texts::turn(turns[1], kNoon + 53s + 3min), u"Working for 3 min"_s);
    }

    // My answer to the question that ended a turn begins another one. An approval does not.
    void aPromptBeginsATurnWithoutARest()
    {
        Told told;
        told.prompt(kNoon);
        told.ask(kNoon + 1min, u"Merge?"_s);
        told.prompt(kNoon + 11min);
        told.state(kNoon + 12min, State::Error);
        told.prompt(kNoon + 20min);
        const std::vector<SessionTurn> turns = told.turns();
        QCOMPARE(turns.size(), size_t(3));
        QVERIFY(turns[0].end == kNoon + 11min);
        QCOMPARE(turns[0].waitedSeconds, 600);
        QCOMPARE(turns[1].workedSeconds, 60);
        QCOMPARE(turns[1].waitedSeconds, 480);
    }

    void silenceAndCiAreNoWork()
    {
        Told told;
        told.prompt(kNoon);
        told.add(kNoon + 1min, ActivityKind::Stuck);
        told.state(kNoon + 21min, State::Working);
        told.state(kNoon + 22min, State::Background).subagents = 1;
        told.state(kNoon + 24min, State::Working);
        told.state(kNoon + 25min, State::Background).waitPr = u"ci"_s;
        told.state(kNoon + 40min, State::Finished);
        const std::vector<SessionTurn> turns = told.turns();
        QCOMPARE(turns.size(), size_t(1));
        QCOMPARE(turns[0].workedSeconds, 5 * 60);
        QCOMPARE(turns[0].waitedSeconds, 0);
        QVERIFY(texts::waited(turns[0]).isEmpty());
    }

    // What came before the first entry is not known.
    void aCutTurnSaysNoTime()
    {
        Told told;
        told.m_state = State::NeedsInput;
        told.state(kNoon, State::Working);
        told.state(kNoon + 1min, State::Finished);
        const std::vector<SessionTurn> turns = told.turns();
        QCOMPARE(turns.size(), size_t(1));
        QVERIFY(turns[0].isCut);
        QCOMPARE(texts::turn(turns[0], kNoon), u"Worked"_s);
    }

    void startsAndEndsAreNoTurns()
    {
        Told told;
        told.add(kNoon - 1min, ActivityKind::Summary).summary = u"Before all"_s;
        told.add(kNoon, ActivityKind::Start);
        told.prompt(kNoon + 1min);
        told.m_state = State::Ended;
        told.add(kNoon + 2min, ActivityKind::End);
        told.m_state = State::Idle;
        told.add(kNoon + 60min, ActivityKind::Start).detail = u"resume"_s;
        told.prompt(kNoon + 61min);
        const SessionTurns read = turnsOf(told.entries());
        QCOMPARE(read.items.size(), size_t(6));
        QCOMPARE(read.items[0].moment.kind, ActivityKind::Summary);
        QVERIFY(read.items[2].turn);
        QVERIFY(read.items[2].turn->end == kNoon + 2min);
        QCOMPARE(read.items[3].moment.kind, ActivityKind::End);
        // While more can be loaded, the summary may belong to a turn that is not here yet.
        QCOMPARE(timelineRows(told.entries(), true, {}).size(),
                 timelineRows(told.entries(), false, {}).size() + 1);
        // It was away, not idle.
        const auto away = std::ranges::find(read.spells, Spent::Away, &Spell::spent);
        QVERIFY(away != read.spells.end());
        QVERIFY(away->from == kNoon + 2min && away->to == kNoon + 60min);
        const std::vector<TimelineRow> rows = timelineRows(told.entries(), true, {});
        QVERIFY(std::ranges::none_of(
            rows, [](const TimelineRow &row) { return row.kind == TimelineRow::Kind::Idle; }));
    }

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

    void rowsNewestFirst()
    {
        using Kind = TimelineRow::Kind;
        Told told;
        told.prompt(kNoon - 24h);
        told.state(kNoon - 24h + 1min, State::Finished);
        told.prompt(kNoon);
        told.ask(kNoon + 1min, u"Which?"_s);
        told.state(kNoon + 2min, State::Working);
        told.state(kNoon + 3min, State::Finished);
        told.prompt(kNoon + 4min); // too soon for a rest of its own
        const auto kindsOf = [](const std::vector<TimelineRow> &rows) {
            std::vector<Kind> kinds;
            for (const TimelineRow &row : rows)
                kinds.push_back(row.kind);
            return kinds;
        };
        std::vector<TimelineRow> rows = timelineRows(told.entries(), true, {});
        QVERIFY(kindsOf(rows) == (std::vector{Kind::Day, Kind::Turn, Kind::Turn, Kind::Idle,
                                              Kind::Day, Kind::Turn}));
        QVERIFY(rows[0].isFirst && !rows[4].isFirst);
        QCOMPARE(rows[0].turns, 2);
        QCOMPARE(rows[0].waits, 1);
        QCOMPARE(texts::turnsOfDay(rows[0].turns, rows[0].waits),
                 u"2 turns, waited for you once"_s);
        QCOMPARE(rows[3].seconds, 24 * 3600 - 60);
        // More of the oldest day may come.
        rows = timelineRows(told.entries(), false, {});
        QVERIFY(!rows[0].isPartial && rows[4].isPartial);

        // An open turn tells its entries from the oldest.
        rows = timelineRows(told.entries(), true, {rows[2].key});
        QVERIFY(rows[2].isOpen);
        QCOMPARE(rows[3].kind, Kind::Entry);
        QCOMPARE(rows[3].entry.state, State::Working);
        QCOMPARE(rows[3].seconds, 60);
        QVERIFY(rows[3].isFirst && !rows[3].isLast);
        QCOMPARE(rows[5].entry.question, u"Which?"_s);
        QCOMPARE(rows[5].seconds, -1);
        QVERIFY(rows[6].isLast);
        QCOMPARE(rows[6].seconds, 60);
    }

    void saysWhatHappened()
    {
        Told told;
        told.prompt(kNoon);
        told.add(kNoon + 1s, ActivityKind::Steps).steps = {u"Read"_s};
        told.ask(kNoon + 2s, u"Which?"_s);
        told.state(kNoon + 3s, State::NeedsInput);
        for (int i = 0; i < 3; ++i) {
            Activity &need = told.add(kNoon + 4s, ActivityKind::Need);
            need.reason = u"approval"_s;
            need.tool = u"Bash"_s;
        }
        told.add(kNoon + 5s, ActivityKind::Steps).steps = {u"Write"_s};
        told.add(kNoon + 6s, ActivityKind::Pull).pull =
            u"https://github.com/example/shop/pull/41"_s;
        told.add(kNoon + 7s, ActivityKind::Summary).summary = u"Old"_s;
        told.add(kNoon + 8s, ActivityKind::Summary).summary = u"Added a cart"_s;
        told.add(kNoon + 9s, ActivityKind::Notice).detail = u"needs_input"_s;
        std::vector<TimelineLine> lines = linesOf(told.turns().front());
        QCOMPARE(textsOf(lines), (QStringList{u"Added a cart"_s, u"Finished 2 steps: Read, Write"_s,
                                              u"Pull request example/shop#41"_s, u"Asked: Which?"_s,
                                              u"Asked for approval: Bash (3 times)"_s}));
        QCOMPARE(lines[2].link, QUrl(u"https://github.com/example/shop/pull/41"_s));

        // Only so many, and the last one says how many are left.
        Activity &failed = told.add(kNoon + 10s, ActivityKind::Need);
        failed.failure.emplace().reason = u"server"_s;
        told.add(kNoon + 11s, ActivityKind::Compact);
        told.add(kNoon + 12s, ActivityKind::Notice).detail = u"pr_merged"_s;
        lines = linesOf(told.turns().front());
        QCOMPARE(lines.size(), size_t(TimelineModel::kMostLines));
        QCOMPARE(lines[1].kind, TimelineLine::Kind::Failure);
        QCOMPARE(lines.back().text, u"and 3 more"_s);
        QVERIFY(lines.back().toolTip.contains(u"The context was compacted"_s));
    }
};

QTEST_GUILESS_MAIN(SessionTurnsTest)
#include "tst_sessionturns.moc"
