#include "TestBoard.h"

#include <QSignalSpy>
#include <QTest>

#include <algorithm>
#include <utility>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{

const QString kLaptop = u"laptop"_s;
const QString kPriority = u"priority"_s;
const QString kNormal = u"normal"_s;
const QString kOnHold = u"on_hold"_s;
const QString kMuted = u"muted"_s;
// Rows that only some collectors of this test have.
const QString kNewer = u"newer"_s;
const QString kPinned = u"pinned"_s;

AttentionTable newerTable()
{
    AttentionTable table = AttentionTable::builtIn();
    table.levels.append({.choice = {.id = kNewer,
                                    .name = u"Newer"_s,
                                    .about = u"For this test."_s,
                                    .icon = u"lucide:flag"_s},
                         .questions = AttentionLevel::Notify::Always,
                         .stuck = AttentionLevel::Notify::Always});
    table.switches.append({.choice = {.id = kPinned,
                                      .name = u"Pinned"_s,
                                      .about = u"For this test."_s,
                                      .icon = u"lucide:infinity"_s},
                           .isKept = true});
    return table;
}

// What the two collectors say of a session, as an app shows it.
struct Said {
    std::optional<SessionAttention> attention;
    QStringList switches;
    SessionStatus::Kind status;
    bool needsMe;
    bool isArchived;

    bool operator==(const Said &) const = default;
};

Said saidOf(TestBoard &board, const Script &script)
{
    const Session session = board->session(script.key());
    return {session.attention, session.switches, session.status.kind, dependsOnMe(session),
            session.archived};
}

QString levelOf(TestBoard &board, const Script &script)
{
    const Session session = board->session(script.key());
    return session.attention ? session.attention->level : QString();
}

QStringList kindsIn(TestBoard &board)
{
    QStringList kinds;
    for (const Notice &notice : board->noticesAfter(0))
        kinds.append(notice.kind);
    return kinds;
}

// Without that I have looked, which On Hold says too while a question waits (tst_seenmarks).
QList<SessionMark> withoutLooks(QList<SessionMark> marks)
{
    marks.removeIf([](const SessionMark &mark) { return mark.kind == SessionMark::Kind::Seen; });
    return marks;
}

// A primary and its secondary, each with a board and a clock of its own, that trade their marks
// only when the test says so. PrimaryMarks does the same over a connection.
struct Pair {
    TestBoard primary;
    TestBoard secondary;

    void apply(const QList<Event> &events)
    {
        primary->apply(events);
        secondary->apply(events);
    }
    void setTime(Time time)
    {
        primary.setTime(time);
        secondary.setTime(time);
    }
    void tickAt(Time time)
    {
        setTime(time);
        primary->tick();
        secondary->tick();
    }
    void reopen()
    {
        primary.reopen();
        secondary.reopen();
    }
    void take()
    {
        const Board::MarksPage page = primary->marksAfter(secondary->marksFetched(), kLaptop);
        secondary->takePrimaryMarks(page.marks, page.newest, kLaptop);
    }
    void send()
    {
        const QList<SessionMark> sent = secondary->pendingMarks(kLaptop);
        secondary->acknowledgeMarks(sent, primary->takeSecondaryMarks(sent, kLaptop));
    }
    void trade()
    {
        send();
        take();
    }
    // The two boards, in the direction that a mark goes: from the first to the second.
    std::pair<TestBoard &, TestBoard &> boards(bool isFromPrimary)
    {
        return isFromPrimary ? std::pair<TestBoard &, TestBoard &>(primary, secondary)
                             : std::pair<TestBoard &, TestBoard &>(secondary, primary);
    }
    bool isSettled()
    {
        const qint64 newest = primary->marksAfter(0, kLaptop).newest;
        trade();
        return secondary->pendingMarks(kLaptop).isEmpty() &&
               primary->marksAfter(0, kLaptop).newest == newest;
    }
};

} // namespace

// How much a session may disturb me, between a primary and its secondary (docs/protocol.md,
// "Marks").
class AttentionMarksTest : public QObject
{
    Q_OBJECT

private slots:
    void goesOverTheWire();
    void theLaterCounts_data();
    void theLaterCounts();
    void aTieGoesToThePrimary();
    void aNoteAloneIsAMark_data() { directions(); }
    void aNoteAloneIsAMark();
    void switchesCountEachForItself();
    void keepsOnlySoManySwitches();
    void aFavoriteIsOneOnBoth_data() { directions(); }
    void aFavoriteIsOneOnBoth();
    void aLevelThatOnlyOneHas_data() { directions(); }
    void aLevelThatOnlyOneHas();
    void silencesOnTheOtherToo_data() { directions(); }
    void silencesOnTheOtherToo();
    void endsAtTheSamePrompt_data() { directions(); }
    void endsAtTheSamePrompt();
    void finishesOnBoth_data() { directions(); }
    void finishesOnBoth();
    void aNoteDoesNotBringItBack_data() { directions(); }
    void aNoteDoesNotBringItBack();
    void hadFinishedBeforeItArrived_data();
    void hadFinishedBeforeItArrived();
    void finishedBeforeItWasSet_data() { directions(); }
    void finishedBeforeItWasSet();
    void hadEndedBeforeItArrived_data() { directions(); }
    void hadEndedBeforeItArrived();
    void theQuestionComesAfterTheLevel_data() { directions(); }
    void theQuestionComesAfterTheLevel();
    void aNewQuestionCameBeforeTheLevel_data() { directions(); }
    void aNewQuestionCameBeforeTheLevel();
    void theLevelWasSetWithoutTheQuestion_data() { directions(); }
    void theLevelWasSetWithoutTheQuestion();
    void theQuestionGoesByAnotherEvent_data() { directions(); }
    void theQuestionGoesByAnotherEvent();
    void aLateQuestionIsNew_data() { directions(); }
    void aLateQuestionIsNew();
    void outlivesTheLog_data() { directions(); }
    void outlivesTheLog();
    void aGuessedQuestionIsTheSame_data() { directions(); }
    void aGuessedQuestionIsTheSame();
    void whatWasAskedAfterTheEndIsTold_data() { directions(); }
    void whatWasAskedAfterTheEndIsTold();
    void takingBackIsAMark_data() { directions(); }
    void takingBackIsAMark();
    void comesBackFromTheClocks_data() { directions(); }
    void comesBackFromTheClocks();
    void staysInMyArchive();
    void theClockStartsWhenIEndedIt();
    void waitsForItsSession();
    void staysOnItsCollectorForOtherComputers();
    void staysWithANewPrimary();
    void isForgottenByOneThatWasMadeThePrimary();

private:
    static void directions()
    {
        QTest::addColumn<bool>("isFromPrimary");
        QTest::newRow("from the primary") << true;
        QTest::newRow("from the secondary") << false;
    }
};

void AttentionMarksTest::goesOverTheWire()
{
    Script s(u"s1"_s);
    TestBoard board;
    board.startOver(newerTable());
    const Event asks = s.ask(kNoon + 1s, u"May I?"_s);
    board->apply({s.turn(kNoon), asks});
    board.setTime(kNoon + 1min);
    const QSignalSpy made(&*board, &Board::markMade);
    board->setAttention(s.key(), kOnHold, u"The vendor"_s);
    board->setSwitches(s.key(), {{kPinned, true}});
    QCOMPARE(made.count(), 2);

    const QString at = timeToText(kNoon + 1min);
    const QJsonObject level{
        {"session"_L1, s.key()},
        {"at"_L1, at},
        {"attention"_L1, QJsonObject{{"level"_L1, kOnHold},
                                     {"note"_L1, "The vendor"_L1},
                                     {"since"_L1, at},
                                     {"wait"_L1, asks.id},
                                     {"known_until"_L1, timeToText(asks.time)}}}};
    const QJsonObject one{{"session"_L1, s.key()},
                          {"at"_L1, at},
                          {"switch"_L1, QJsonObject{{"id"_L1, kPinned}, {"on"_L1, true}}}};
    const QJsonObject look{{"session"_L1, s.key()},
                           {"at"_L1, at},
                           {"seen"_L1, QJsonObject{{"until"_L1, timeToText(asks.time)}}}};
    const QList<SessionMark> all = board->pendingMarks(kLaptop);
    QCOMPARE(all.size(), 3);
    QCOMPARE(all.first().toJson(), look);
    QCOMPARE(SessionMark::fromJson(look), all.first(1));
    const QList<SessionMark> marks = withoutLooks(all);
    QCOMPARE(marks.size(), 2);
    QCOMPARE(marks.first().toJson(), level);
    QCOMPARE(marks.last().toJson(), one);
    QCOMPARE(SessionMark::fromJson(level), marks.first(1));
    QCOMPARE(SessionMark::fromJson(one), marks.last(1));
    QCOMPARE(board->marksAfter(0, kLaptop).marks, all);
    board.reopen();
    QCOMPARE(board->pendingMarks(kLaptop), all);
    QCOMPARE(board->marksAfter(0, kLaptop).marks, all);
}

void AttentionMarksTest::theLaterCounts_data()
{
    QTest::addColumn<bool>("isPrimarysLater");
    QTest::addColumn<bool>("isAskedFirst"); // as in the first round of a connection
    for (const bool isPrimarys : {true, false}) {
        for (const bool isAskedFirst : {true, false}) {
            QTest::addRow("%s, %s",
                          isPrimarys ? "the primary's is later" : "the secondary's is later",
                          isAskedFirst ? "asked first" : "sent first")
                << isPrimarys << isAskedFirst;
        }
    }
}

// Both were changed while neither could reach the other, and were started again meanwhile.
void AttentionMarksTest::theLaterCounts()
{
    QFETCH(const bool, isPrimarysLater);
    QFETCH(const bool, isAskedFirst);
    Script s(u"s1"_s);
    Pair both;
    both.apply({s.turn(kNoon), s.ask(kNoon, u"May I?"_s)});
    auto [later, earlier] = both.boards(isPrimarysLater);
    earlier.setTime(kNoon + 1min);
    earlier->setAttention(s.key(), kOnHold, u"The vendor"_s);
    later.setTime(kNoon + 2min);
    later->setAttention(s.key(), kMuted, u"Tomorrow"_s);
    both.reopen();
    both.setTime(kNoon + 1h);
    if (isAskedFirst)
        both.take();
    both.trade();
    both.reopen();
    for (TestBoard *board : {&both.primary, &both.secondary}) {
        const auto attention = (*board)->session(s.key()).attention;
        QVERIFY(attention.has_value());
        QCOMPARE(attention->level, kMuted);
        QCOMPARE(attention->note, u"Tomorrow"_s);
        QCOMPARE(attention->since, kNoon + 2min);
    }
    QCOMPARE(saidOf(both.primary, s), saidOf(both.secondary, s));
    QVERIFY(both.isSettled());

    // Back to the default one, which is a mark too.
    earlier.setTime(kNoon + 2h);
    earlier->setAttention(s.key(), kNormal, {});
    both.trade();
    QCOMPARE(levelOf(both.primary, s), QString());
    QCOMPARE(levelOf(both.secondary, s), QString());
    QVERIFY(saidOf(both.primary, s).needsMe && saidOf(both.secondary, s).needsMe);
    QVERIFY(both.isSettled());
}

void AttentionMarksTest::aTieGoesToThePrimary()
{
    for (const bool isAskedFirst : {true, false}) {
        Script s(u"s1"_s);
        Pair both;
        both.apply({s.turn(kNoon)});
        both.setTime(kNoon + 1min);
        both.primary->setAttention(s.key(), kOnHold, {});
        both.secondary->setAttention(s.key(), kMuted, {});
        if (isAskedFirst)
            both.take();
        both.trade();
        QCOMPARE(levelOf(both.primary, s), kOnHold);
        QCOMPARE(levelOf(both.secondary, s), kOnHold);
        QVERIFY(both.isSettled());
    }
}

void AttentionMarksTest::aNoteAloneIsAMark()
{
    QFETCH(const bool, isFromPrimary);
    Script s(u"s1"_s);
    Pair both;
    both.apply({s.turn(kNoon), s.ask(kNoon, u"May I?"_s)});
    both.setTime(kNoon + 1min);
    auto [from, to] = both.boards(isFromPrimary);
    from->setAttention(s.key(), kOnHold, u"The vendor"_s);
    both.trade();
    QCOMPARE(saidOf(from, s), saidOf(to, s));

    // Each says something else of why. The later one counts, and the level goes on as it was.
    to.setTime(kNoon + 2min);
    to->setAttention(s.key(), kOnHold, u"The lawyer"_s);
    from.setTime(kNoon + 3min);
    from->setAttention(s.key(), kOnHold, u"The designer"_s);
    both.trade();
    for (TestBoard *board : {&from, &to}) {
        const auto attention = (*board)->session(s.key()).attention;
        QCOMPARE(attention->note, u"The designer"_s);
        QCOMPARE(attention->since, kNoon + 1min);
        QVERIFY(!attention->counts);
    }
    QVERIFY(both.isSettled());

    // Later than a new level too: what I said last is that it is on hold.
    from.setTime(kNoon + 4min);
    from->setAttention(s.key(), kMuted, {});
    to.setTime(kNoon + 5min);
    to->setAttention(s.key(), kOnHold, QString());
    both.trade();
    QCOMPARE(levelOf(from, s), kOnHold);
    QCOMPARE(from->session(s.key()).attention->note, QString());
    QCOMPARE(saidOf(from, s), saidOf(to, s));
}

void AttentionMarksTest::switchesCountEachForItself()
{
    AttentionTable table = newerTable();
    table.switches.append({.choice = {.id = u"other"_s, .name = u"Other"_s}});
    Script s(u"s1"_s);
    Pair both;
    both.primary.startOver(table);
    both.secondary.startOver(table);
    both.apply({s.turn(kNoon)});
    both.primary->setSwitches(s.key(), {{kPinned, true}});
    both.secondary.setTime(kNoon + 1min);
    both.secondary->setSwitches(s.key(), {{u"other"_s, true}});
    both.secondary->setAttention(s.key(), kMuted, {});
    both.trade();
    QCOMPARE(both.primary->session(s.key()).switches, (QStringList{kPinned, u"other"_s}));
    QCOMPARE(levelOf(both.primary, s), kMuted);
    QCOMPARE(saidOf(both.primary, s), saidOf(both.secondary, s));

    both.setTime(kNoon + 2min);
    both.secondary->setSwitches(s.key(), {{kPinned, false}});
    both.trade();
    QCOMPARE(both.primary->session(s.key()).switches, QStringList{u"other"_s});
    QCOMPARE(saidOf(both.primary, s), saidOf(both.secondary, s));
    QVERIFY(both.isSettled());
}

// Of switches that the board does not have, as those of a newer collector.
void AttentionMarksTest::keepsOnlySoManySwitches()
{
    Script s(u"s1"_s);
    Pair both;
    both.apply({s.turn(kNoon)});
    QList<SessionMark> marks;
    for (int i = 0; i < 100; ++i) {
        SessionMark mark{s.key(), SessionMark::Kind::Switch, false, std::nullopt, kNoon + 1min};
        mark.id = u"new%1"_s.arg(i);
        mark.isOn = true;
        marks.append(mark);
    }
    both.setTime(kNoon + 1min);
    both.primary->takeSecondaryMarks(marks, kLaptop);
    QCOMPARE(both.primary->marksAfter(0, kLaptop).marks.size(), 32);
    // One that is there still changes.
    marks.first().isOn = false;
    marks.first().at = kNoon + 2min;
    both.setTime(kNoon + 2min);
    both.primary->takeSecondaryMarks({marks.first()}, kLaptop);
    const QList<SessionMark> now = both.primary->marksAfter(0, kLaptop).marks;
    QCOMPARE(now.size(), 32);
    QVERIFY(now.contains(marks.first()));
}

void AttentionMarksTest::aFavoriteIsOneOnBoth()
{
    QFETCH(const bool, isFromPrimary);
    const QString favorite = u"favorite"_s;
    Script s(u"s1"_s);
    Pair both;
    both.apply({s.turn(kNoon), s.turnEnd(kNoon + 1min)});
    both.setTime(kNoon + 2min);
    auto [from, to] = both.boards(isFromPrimary);
    from->setSwitches(s.key(), {{favorite, true}});
    both.trade();
    both.reopen();
    QCOMPARE(to->session(s.key()).switches, QStringList{favorite});
    both.tickAt(kNoon + 24h * 8);
    QVERIFY(!from->session(s.key()).archived && !to->session(s.key()).archived);
    QCOMPARE(saidOf(from, s), saidOf(to, s));
    // It can be turned off on the other one.
    to->setSwitches(s.key(), {{favorite, false}});
    both.trade();
    QVERIFY(from->session(s.key()).switches.isEmpty() && to->session(s.key()).switches.isEmpty());
    QVERIFY(both.isSettled());
}

// The other collector is of a version without them: it keeps them, and they count as nothing there.
void AttentionMarksTest::aLevelThatOnlyOneHas()
{
    QFETCH(const bool, isFromPrimary);
    Script s(u"s1"_s);
    Pair both;
    auto [from, to] = both.boards(isFromPrimary);
    from.startOver(newerTable());
    both.apply({s.turn(kNoon), s.ask(kNoon, u"May I?"_s)});
    to->setAttention(s.key(), kOnHold, {});
    both.trade();
    both.setTime(kNoon + 1min);
    from->setAttention(s.key(), kNewer, u"Why"_s);
    from->setSwitches(s.key(), {{kPinned, true}});
    both.trade();
    const Session there = to->session(s.key());
    QVERIFY(!there.attention && there.switches.isEmpty());
    QVERIFY(dependsOnMe(there));
    QCOMPARE(levelOf(from, s), kNewer);

    // It passes them on, unchanged, to whoever asks it.
    const QList<SessionMark> marks = withoutLooks(to->marksAfter(0, kLaptop).marks);
    QCOMPARE(marks.size(), 2);
    QCOMPARE(marks.first().id, kNewer);
    QCOMPARE(marks.first().note, u"Why"_s);
    QCOMPARE(marks.last().id, kPinned);
    QCOMPARE(marks, withoutLooks(from->marksAfter(0, kLaptop).marks));
    QVERIFY(both.isSettled());

    // They count there once it is updated.
    to.setAttentionTable(newerTable());
    to.reopen();
    QCOMPARE(levelOf(to, s), kNewer);
    QCOMPARE(saidOf(to, s), saidOf(from, s));
}

void AttentionMarksTest::silencesOnTheOtherToo()
{
    QFETCH(const bool, isFromPrimary);
    Script s(u"s1"_s), other(u"s2"_s);
    Pair both;
    both.apply({s.turn(kNoon), s.ask(kNoon, u"May I?"_s), other.turn(kNoon),
                other.ask(kNoon, u"And I?"_s)});
    both.tickAt(kNoon + 1min);
    auto [from, to] = both.boards(isFromPrimary);
    QCOMPARE(kindsIn(to).size(), 2);
    from->setAttention(s.key(), kMuted, {});

    const QSignalSpy handled(&*to, &Board::noticesHandled);
    const QSignalSpy changed(&*to, &Board::sessionsChanged);
    const QSignalSpy made(&*to, &Board::markMade);
    both.trade();
    QCOMPARE(handled.count(), 1);
    QCOMPARE(changed.count(), 1);
    QCOMPARE(changed.first().first().value<QSet<QString>>(), QSet<QString>{s.key()});
    QCOMPARE(made.count(), 0); // it is not this one's to send
    QVERIFY(to->pendingMarks(kLaptop).isEmpty());
    QCOMPARE(kindsIn(to).size(), 1);
    QCOMPARE(to->noticesAfter(0).first().sessionId, other.key());
    QCOMPARE(to->waitingSessions().needInput, QStringList{other.key()});
    // Again, as after an answer that was lost: nothing more.
    to->takeSecondaryMarks(from->marksAfter(0, kLaptop).marks, kLaptop);
    to->takePrimaryMarks(from->marksAfter(0, kLaptop).marks, 0, kLaptop);
    QCOMPARE(handled.count(), 1);
    QCOMPARE(changed.count(), 1);
    both.tickAt(kNoon + 10min);
    QCOMPARE(kindsIn(to).size(), 1);
}

// The session's computer is ahead, so the level counts from its last prompt on: also where that
// prompt came later than the level.
void AttentionMarksTest::endsAtTheSamePrompt()
{
    QFETCH(const bool, isFromPrimary);
    Script s(u"s1"_s);
    Pair both;
    auto [from, to] = both.boards(isFromPrimary);
    const QList<Event> events{s.start(kNoon + 4min), s.turn(kNoon + 5min)};
    to->apply(events.first(1));
    from->apply(events);
    both.setTime(kNoon + 1min);
    from->setAttention(s.key(), kOnHold, {});
    both.trade();
    QCOMPARE(to->session(s.key()).attention->since, kNoon + 5min);
    to->apply(events.last(1));
    QCOMPARE(levelOf(to, s), kOnHold);
    both.reopen();
    both.apply({s.turn(kNoon + 5min + 1ms)});
    QCOMPARE(levelOf(from, s), QString());
    QCOMPARE(levelOf(to, s), QString());
    QVERIFY(both.isSettled()); // that it ended is no mark
}

// Each tells of the turn, with the same wait, so that a computer shows it once. The end is no mark.
void AttentionMarksTest::finishesOnBoth()
{
    QFETCH(const bool, isFromPrimary);
    Script s(u"s1"_s);
    Pair both;
    both.apply({s.turn(kNoon)});
    both.setTime(kNoon + 1min);
    auto [from, to] = both.boards(isFromPrimary);
    from->setAttention(s.key(), kPriority, u"The release"_s);
    both.trade();
    QCOMPARE(saidOf(from, s), saidOf(to, s));
    QCOMPARE(levelOf(to, s), kPriority);
    QVERIFY(both.isSettled());

    const QSignalSpy madeHere(&*from, &Board::markMade), madeThere(&*to, &Board::markMade);
    both.apply({s.turnEnd(kNoon + 2min)});
    both.tickAt(kNoon + 3min);
    QStringList waits;
    for (TestBoard *board : {&from, &to}) {
        QCOMPARE(kindsIn(*board), QStringList{u"turn_finished"_s});
        QCOMPARE(levelOf(*board, s), QString());
        waits.append((*board)->noticesAfter(0).first().waitEventId);
    }
    QCOMPARE(waits.first(), waits.last());
    QCOMPARE(madeHere.count() + madeThere.count(), 0);
    QVERIFY(both.isSettled());
    both.reopen();
    both.apply({s.turn(kNoon + 4min), s.turnEnd(kNoon + 5min)});
    both.tickAt(kNoon + 6min);
    QCOMPARE(kindsIn(from).size() + kindsIn(to).size(), 2);
}

// It was written before the turn finished, and comes only after that.
void AttentionMarksTest::aNoteDoesNotBringItBack()
{
    QFETCH(const bool, isFromPrimary);
    Script s(u"s1"_s);
    Pair both;
    both.apply({s.turn(kNoon)});
    both.setTime(kNoon + 1min);
    auto [from, to] = both.boards(isFromPrimary);
    from->setAttention(s.key(), kPriority, {});
    both.trade();
    from.setTime(kNoon + 2min);
    from->setAttention(s.key(), kPriority, u"The release"_s);
    both.apply({s.turnEnd(kNoon + 3min)});
    both.tickAt(kNoon + 4min);
    QCOMPARE(levelOf(to, s), QString());
    both.trade();
    both.tickAt(kNoon + 5min);
    for (TestBoard *board : {&from, &to}) {
        QCOMPARE(levelOf(*board, s), QString());
        QCOMPARE(kindsIn(*board).size(), 1);
    }
    QVERIFY(both.isSettled());
}

void AttentionMarksTest::hadFinishedBeforeItArrived_data()
{
    QTest::addColumn<bool>("isFromPrimary");
    QTest::addColumn<QString>("since"); // what came after the turn
    QTest::addColumn<std::chrono::minutes>("later");
    QTest::addColumn<bool>("isTold"); // by the collector that the level comes to
    for (const bool isFromPrimary : {true, false}) {
        const char *from = isFromPrimary ? "the primary" : "the secondary";
        QTest::addRow("just now, from %s", from) << isFromPrimary << QString() << 5min << true;
        QTest::addRow("it goes on by my prompt, from %s", from)
            << isFromPrimary << u"mine"_s << 5min << false;
        QTest::addRow("it goes on by itself, from %s", from)
            << isFromPrimary << u"own"_s << 5min << false;
        QTest::addRow("stale, from %s", from) << isFromPrimary << QString() << 13 * 60min << false;
        QTest::addRow("archived, from %s", from) << isFromPrimary << u"end"_s << 120min << false;
    }
}

// It was told where I set the level. The other collector tells it when it is still news, as it
// does of a question, and the level is over on both.
void AttentionMarksTest::hadFinishedBeforeItArrived()
{
    QFETCH(const bool, isFromPrimary);
    QFETCH(const QString, since);
    QFETCH(const std::chrono::minutes, later);
    QFETCH(const bool, isTold);
    Script s(u"s1"_s);
    Pair both;
    both.apply({s.turn(kNoon)});
    both.setTime(kNoon + 1min);
    auto [from, to] = both.boards(isFromPrimary);
    from->setAttention(s.key(), kPriority, {});
    both.apply({s.turnEnd(kNoon + 2min)});
    both.tickAt(kNoon + 3min);
    QCOMPARE(kindsIn(from), QStringList{u"turn_finished"_s});
    if (since == "end"_L1) {
        both.apply({s.end(kNoon + 4min)});
    } else if (!since.isEmpty()) {
        Event next = s.turn(kNoon + 4min);
        next.isOwnPrompt = since == "own"_L1;
        both.apply({next});
    }
    both.tickAt(kNoon + later);
    both.trade();
    both.tickAt(kNoon + later + 1min);
    QCOMPARE(kindsIn(to).size(), isTold ? 1 : 0);
    QCOMPARE(levelOf(from, s), QString());
    QCOMPARE(levelOf(to, s), QString());
    QVERIFY(both.isSettled());
    both.reopen();
    QCOMPARE(levelOf(to, s), QString());
}

// Its end reaches the other collector only after the level.
void AttentionMarksTest::finishedBeforeItWasSet()
{
    QFETCH(const bool, isFromPrimary);
    Script s(u"s1"_s);
    Pair both;
    both.apply({s.turn(kNoon)});
    const Event finish = s.turnEnd(kNoon + 1min);
    auto [from, to] = both.boards(isFromPrimary);
    from->apply({finish});
    both.setTime(kNoon + 2min);
    from->setAttention(s.key(), kPriority, {});
    both.trade();
    to->apply({finish});
    both.tickAt(kNoon + 3min);
    for (TestBoard *board : {&from, &to}) {
        QCOMPARE(kindsIn(*board), QStringList());
        QCOMPARE(levelOf(*board, s), kPriority);
    }
    both.apply({s.turn(kNoon + 4min), s.turnEnd(kNoon + 5min)});
    both.tickAt(kNoon + 6min);
    for (TestBoard *board : {&from, &to}) {
        QCOMPARE(kindsIn(*board), QStringList{u"turn_finished"_s});
        QCOMPARE(levelOf(*board, s), QString());
    }
}

void AttentionMarksTest::hadEndedBeforeItArrived()
{
    QFETCH(const bool, isFromPrimary);
    Script s(u"s1"_s);
    Pair both;
    auto [from, to] = both.boards(isFromPrimary);
    both.apply({s.turn(kNoon)});
    both.setTime(kNoon + 1min);
    from->setAttention(s.key(), kMuted, {});
    const Event prompt = s.turn(kNoon + 2min);
    both.apply({prompt, s.ask(kNoon + 3min, u"May I?"_s)});
    both.tickAt(kNoon + 4min);
    QCOMPARE(kindsIn(from), QStringList{u"needs_input"_s});
    QCOMPARE(kindsIn(to), QStringList{u"needs_input"_s});

    const QSignalSpy handled(&*to, &Board::noticesHandled);
    both.trade();
    QCOMPARE(levelOf(to, s), QString());
    QCOMPARE(handled.count(), 0);
    QCOMPARE(kindsIn(to), QStringList{u"needs_input"_s});
    QCOMPARE(to->waitingSessions().needInput, QStringList{s.key()});
    both.tickAt(kNoon + 10min);
    QCOMPARE(kindsIn(to).size(), 1);
    QCOMPARE(saidOf(from, s), saidOf(to, s));
}

// The laptop was offline: its marks reach the other collector before the events do.
void AttentionMarksTest::theQuestionComesAfterTheLevel()
{
    QFETCH(const bool, isFromPrimary);
    Script s(u"s1"_s);
    Pair both;
    auto [from, to] = both.boards(isFromPrimary);
    const QList<Event> late{s.tool(kNoon + 2min), s.ask(kNoon + 3min, u"And now?"_s)};
    const QList<Event> early{s.turn(kNoon), s.ask(kNoon + 1min, u"May I?"_s)};
    to->apply(early);
    from->apply(early);
    from->apply(late);
    both.setTime(kNoon + 4min);
    from->setAttention(s.key(), kOnHold, {});
    both.trade();
    // Until then it shows the question from before, which I did not leave open either.
    QCOMPARE(to->session(s.key()).status.kind, SessionStatus::Kind::SetAside);
    to->apply(late);
    to->tick();
    QCOMPARE(saidOf(to, s), saidOf(from, s));
    QVERIFY(!saidOf(to, s).needsMe);
    QCOMPARE(kindsIn(to), QStringList());
}

// What the session asked after I set the level counts on both, also where it was there first.
void AttentionMarksTest::aNewQuestionCameBeforeTheLevel()
{
    QFETCH(const bool, isFromPrimary);
    for (const bool isToldBefore : {true, false}) {
        Script s(u"s1"_s);
        Pair both;
        auto [from, to] = both.boards(isFromPrimary);
        both.apply({s.turn(kNoon), s.ask(kNoon, u"May I?"_s)});
        both.tickAt(kNoon + 1min);
        from->setAttention(s.key(), kOnHold, {});
        both.apply({s.tool(kNoon + 2min), s.ask(kNoon + 3min, u"And now?"_s)});
        both.tickAt(kNoon + 3min + (isToldBefore ? 1min : 1s));
        QCOMPARE(kindsIn(to).size(), isToldBefore ? 2 : 1);
        both.trade();
        // The notice of the first question goes, and the one of the second stays or comes.
        both.tickAt(kNoon + 5min);
        QCOMPARE(kindsIn(to), QStringList{u"needs_input"_s});
        QCOMPARE(to->noticesAfter(0).first().question, u"And now?"_s);
        QCOMPARE(kindsIn(from), kindsIn(to));
        QVERIFY(saidOf(to, s).needsMe);
        QCOMPARE(saidOf(to, s), saidOf(from, s));
        QCOMPARE(levelOf(to, s), kOnHold);
    }
}

// I set it where the question had not come yet, so I have not seen it: it counts on both.
void AttentionMarksTest::theLevelWasSetWithoutTheQuestion()
{
    QFETCH(const bool, isFromPrimary);
    Script s(u"s1"_s);
    Pair both;
    auto [from, to] = both.boards(isFromPrimary);
    const Event turn = s.turn(kNoon);
    const Event asks = s.ask(kNoon + 1min, u"May I?"_s);
    both.apply({turn});
    to->apply({asks});
    both.tickAt(kNoon + 2min);
    QCOMPARE(kindsIn(to).size(), 1);
    from->setAttention(s.key(), kOnHold, {});
    both.trade();
    QCOMPARE(kindsIn(to).size(), 1);
    from->apply({asks});
    both.tickAt(kNoon + 3min);
    QCOMPARE(kindsIn(from).size(), 1);
    QVERIFY(saidOf(from, s).needsMe);
    QCOMPARE(saidOf(to, s), saidOf(from, s));
}

// One of the two never had the event that asked first, only the one that said it again.
void AttentionMarksTest::theQuestionGoesByAnotherEvent()
{
    QFETCH(const bool, isFromPrimary);
    for (const bool isLostAtSource : {true, false}) {
        Script s(u"s1"_s);
        Pair both;
        auto [from, to] = both.boards(isFromPrimary);
        const Event turn = s.turn(kNoon);
        const Event first = s.ask(kNoon + 1s, u"May I?"_s);
        const Event again = s.ask(kNoon + 5s, u"May I?"_s);
        TestBoard &all = isLostAtSource ? to : from;
        TestBoard &some = isLostAtSource ? from : to;
        all->apply({turn, first, again});
        some->apply({turn, again});
        QVERIFY(all->session(s.key()).wait != some->session(s.key()).wait);
        both.tickAt(kNoon + 1min);
        from->setAttention(s.key(), kOnHold, {});
        both.trade();
        for (int opened = 0; opened < 2; ++opened) {
            QVERIFY(!saidOf(to, s).needsMe);
            QCOMPARE(saidOf(to, s), saidOf(from, s));
            QCOMPARE(kindsIn(to), QStringList());
            both.reopen();
        }
        // A new one counts as ever, though the state is the same.
        both.apply({s.ask(kNoon + 2min, u"And I?"_s, u"a2"_s)});
        QVERIFY(saidOf(to, s).needsMe);
        QCOMPARE(saidOf(to, s), saidOf(from, s));
    }
}

// It was asked before I set the level, and reached both collectors only after it.
void AttentionMarksTest::aLateQuestionIsNew()
{
    QFETCH(const bool, isFromPrimary);
    Script s(u"s1"_s);
    Pair both;
    auto [from, to] = both.boards(isFromPrimary);
    both.apply(
        {s.turn(kNoon), s.ask(kNoon + 1s, u"May I?"_s, u"a1"_s), s.tool(kNoon + 5s, u"a3"_s)});
    both.setTime(kNoon + 1min);
    from->setAttention(s.key(), kOnHold, {});
    both.trade();
    QVERIFY(!saidOf(from, s).needsMe && !saidOf(to, s).needsMe);
    both.apply({s.ask(kNoon + 3s, u"And I?"_s, u"a2"_s)});
    QVERIFY(saidOf(from, s).needsMe);
    QCOMPARE(saidOf(to, s), saidOf(from, s));
}

void AttentionMarksTest::outlivesTheLog()
{
    QFETCH(const bool, isFromPrimary);
    Script s(u"s1"_s);
    Pair both;
    auto [from, to] = both.boards(isFromPrimary);
    const Event turn = s.turn(kNoon);
    const Event first = s.ask(kNoon + 1s, u"May I?"_s);
    const Event again = s.ask(kNoon + 5s, u"May I?"_s);
    from->apply({turn, again});
    to->apply({turn, first, again});
    both.setTime(kNoon + 24h * 40);
    for (TestBoard *board : {&from, &to}) {
        while ((*board)->prune()) {
        }
        QCOMPARE(board->store().eventCount(), 0);
        board->reopen();
    }
    from->setAttention(s.key(), kOnHold, {});
    both.trade();
    both.reopen();
    QVERIFY(from->session(s.key()).wait != to->session(s.key()).wait);
    QVERIFY(!saidOf(to, s).needsMe);
    QCOMPARE(saidOf(to, s), saidOf(from, s));
}

// Worked out from a tool's silence, by each collector for itself.
void AttentionMarksTest::aGuessedQuestionIsTheSame()
{
    QFETCH(const bool, isFromPrimary);
    Script s(u"s1"_s);
    Pair both;
    auto [from, to] = both.boards(isFromPrimary);
    both.apply({s.turn(kNoon), s.call(kNoon + 1s)});
    both.tickAt(kNoon + 5min);
    QVERIFY(saidOf(from, s).needsMe);
    from->setAttention(s.key(), kOnHold, {});
    both.trade();
    QVERIFY(!saidOf(from, s).needsMe);
    QCOMPARE(saidOf(to, s), saidOf(from, s));
    QCOMPARE(kindsIn(to), kindsIn(from));
}

// The other one still silenced it, and did not know that I had taken the level back.
void AttentionMarksTest::whatWasAskedAfterTheEndIsTold()
{
    QFETCH(const bool, isFromPrimary);
    Script s(u"s1"_s);
    Pair both;
    auto [from, to] = both.boards(isFromPrimary);
    both.apply({s.turn(kNoon), s.ask(kNoon, u"May I?"_s)});
    from->setAttention(s.key(), kMuted, {});
    both.trade();
    both.setTime(kNoon + 1min);
    from->setAttention(s.key(), kNormal, {});
    both.tickAt(kNoon + 2min);
    QCOMPARE(kindsIn(from), QStringList()); // that one I have seen
    both.apply({s.tool(kNoon + 3min), s.ask(kNoon + 4min, u"And now?"_s)});
    both.tickAt(kNoon + 5min);
    QCOMPARE(kindsIn(from), QStringList{u"needs_input"_s});
    QCOMPARE(kindsIn(to), QStringList());
    both.trade();
    both.tickAt(kNoon + 6min);
    QCOMPARE(kindsIn(to), QStringList{u"needs_input"_s});
    QCOMPARE(saidOf(to, s), saidOf(from, s));
}

// "Take Back" of what On Hold set aside changes the level's row, so the count is the same on both.
void AttentionMarksTest::takingBackIsAMark()
{
    QFETCH(const bool, isFromPrimary);
    Script s(u"s1"_s);
    Pair both;
    auto [from, to] = both.boards(isFromPrimary);
    both.apply({s.turn(kNoon), s.ask(kNoon, u"May I?"_s)});
    from->setAttention(s.key(), kOnHold, u"The vendor"_s);
    both.trade();
    both.setTime(kNoon + 1min);
    const QSignalSpy made(&*from, &Board::markMade);
    from->setAside(s.key(), {});
    QCOMPARE(made.count(), 1);
    both.trade();
    QVERIFY(saidOf(to, s).needsMe);
    QCOMPARE(levelOf(to, s), kOnHold);
    QCOMPARE(saidOf(to, s), saidOf(from, s));
    both.tickAt(kNoon + 5min);
    QCOMPARE(kindsIn(from), QStringList());
    QCOMPARE(kindsIn(to), QStringList());
    QVERIFY(both.isSettled());
}

// The laptop was offline for a day. The other collector had archived the session by its clock
// before it heard that I keep it.
void AttentionMarksTest::comesBackFromTheClocks()
{
    QFETCH(const bool, isFromPrimary);
    Script s(u"s1"_s), over(u"s2"_s);
    Pair both;
    auto [from, to] = both.boards(isFromPrimary);
    both.apply({s.turn(kNoon), s.end(kNoon + 1min), over.turn(kNoon), over.end(kNoon + 1min)});
    from.setTime(kNoon + 2min);
    from->setAttention(s.key(), kOnHold, {});
    both.tickAt(kNoon + 24h);
    QVERIFY(to->session(s.key()).archived && !from->session(s.key()).archived);
    // I set it here only now, when the clocks had archived it on both.
    from->setAttention(over.key(), kOnHold, {});
    both.trade();
    both.tickAt(kNoon + 25h);
    both.reopen();
    QVERIFY(!to->session(s.key()).archived);
    QVERIFY(to->session(over.key()).archived);
    QCOMPARE(saidOf(to, s), saidOf(from, s));
    QCOMPARE(saidOf(to, over), saidOf(from, over));
}

void AttentionMarksTest::staysInMyArchive()
{
    Script s(u"s1"_s);
    Pair both;
    both.apply({s.turn(kNoon), s.end(kNoon + 1min)});
    both.secondary.setTime(kNoon + 2min);
    both.secondary->setAttention(s.key(), kOnHold, {});
    both.primary.setTime(kNoon + 3min);
    both.primary->setArchived(s.key(), true);
    both.trade();
    QVERIFY(both.primary->session(s.key()).archived);
    QCOMPARE(saidOf(both.primary, s), saidOf(both.secondary, s));
    QCOMPARE(levelOf(both.primary, s), kOnHold);
}

void AttentionMarksTest::theClockStartsWhenIEndedIt()
{
    Script s(u"s1"_s);
    Pair both;
    both.apply({s.turn(kNoon), s.end(kNoon + 1min)});
    both.secondary->setAttention(s.key(), kMuted, {});
    both.trade();
    both.setTime(kNoon + 24h);
    both.secondary->setAttention(s.key(), kNormal, {});
    both.setTime(kNoon + 24h + 30min);
    both.trade();
    both.tickAt(kNoon + 25h - 1s);
    QVERIFY(!both.primary->session(s.key()).archived);
    QVERIFY(!both.secondary->session(s.key()).archived);
    both.tickAt(kNoon + 25h);
    QVERIFY(both.primary->session(s.key()).archived);
    QVERIFY(both.secondary->session(s.key()).archived);
}

void AttentionMarksTest::waitsForItsSession()
{
    Script s(u"s1"_s);
    Pair both;
    const Event turn = s.turn(kNoon);
    both.secondary->apply({turn});
    both.secondary->setAttention(s.key(), kOnHold, {});
    both.setTime(kNoon + Board::kMarkWait);
    both.trade();
    QCOMPARE(both.secondary->pendingMarks(kLaptop).size(), 1);
    both.secondary.reopen();
    // Sent once more, and then given up.
    both.setTime(kNoon + Board::kMarkWait + 1ms);
    QCOMPARE(both.secondary->pendingMarks(kLaptop).size(), 1);
    both.trade();
    QVERIFY(both.secondary->pendingMarks(kLaptop).isEmpty());

    // One made while the last one was on its way goes too.
    both.primary->apply({turn});
    both.secondary->setAttention(s.key(), kMuted, {});
    const QList<SessionMark> sent = both.secondary->pendingMarks(kLaptop);
    both.setTime(kNoon + Board::kMarkWait + 1s);
    both.secondary->setAttention(s.key(), kMuted, u"Tomorrow"_s);
    both.secondary->acknowledgeMarks(sent, both.primary->takeSecondaryMarks(sent, kLaptop));
    QCOMPARE(both.secondary->pendingMarks(kLaptop).size(), 1);
    both.trade();
    QCOMPARE(both.primary->session(s.key()).attention->note, u"Tomorrow"_s);
}

void AttentionMarksTest::staysOnItsCollectorForOtherComputers()
{
    Script s(u"s1"_s), other(u"s2"_s);
    Pair both;
    // Of another computer with the same name, on the secondary.
    both.secondary->apply({s.turn(kNoon)},
                          {.machine = 2, .name = kLaptop, .isOtherComputer = true});
    both.primary->apply({s.turn(kNoon)});
    both.secondary->setAttention(s.key(), kMuted, {});
    QVERIFY(both.secondary->pendingMarks(kLaptop).isEmpty());
    both.setTime(kNoon + 1min);
    both.primary->setAttention(s.key(), kOnHold, {});
    both.trade();
    QCOMPARE(levelOf(both.secondary, s), kMuted);

    // Of another computer, on the primary.
    Event desk = other.turn(kNoon);
    desk.machine = u"desk"_s;
    both.primary->apply({desk});
    both.primary->setAttention(other.key(), kOnHold, {});
    QVERIFY(
        std::ranges::none_of(both.primary->marksAfter(0, kLaptop).marks,
                             [&](const SessionMark &mark) { return mark.session == other.key(); }));
    SessionMark mark = both.primary->marksAfter(0, u"desk"_s).marks.first();
    mark.id = kMuted;
    mark.at += 1min;
    both.primary->takeSecondaryMarks({mark}, kLaptop);
    QCOMPARE(levelOf(both.primary, other), kOnHold);
}

void AttentionMarksTest::staysWithANewPrimary()
{
    Script s(u"s1"_s);
    TestBoard secondary;
    secondary->apply({s.turn(kNoon)});
    secondary->takeCopy({}, {}, {}, u"home"_s, [] {});
    secondary->setAttention(s.key(), kOnHold, {});
    secondary->followCopy(u"home"_s, u"new"_s);
    QCOMPARE(secondary->pendingMarks(kLaptop).size(), 1);
}

void AttentionMarksTest::isForgottenByOneThatWasMadeThePrimary()
{
    Script s(u"s1"_s);
    TestBoard secondary;
    secondary->apply({s.turn(kNoon)});
    secondary->takeCopy({}, {}, {}, u"home"_s, [] {});
    secondary->setAttention(s.key(), kOnHold, {});
    QVERIFY(secondary->leaveCopy());
    QVERIFY(secondary->pendingMarks(kLaptop).isEmpty());
    secondary.reopen();
    QVERIFY(secondary->pendingMarks(kLaptop).isEmpty());
    QCOMPARE(levelOf(secondary, s), kOnHold);
}

QTEST_GUILESS_MAIN(AttentionMarksTest)
#include "tst_attentionmarks.moc"
