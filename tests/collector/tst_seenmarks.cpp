#include "TestBoard.h"
#include "protocol/Json.h"

#include <QRandomGenerator>
#include <QSignalSpy>
#include <QTest>

#include <functional>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{

using Kind = SessionMark::Kind;

const QString kLaptop = u"laptop"_s;

// The agent goes on by itself.
Event own(Script &script, Time time)
{
    Event made = script.turn(time);
    made.isOwnPrompt = true;
    return made;
}

Event failed(Script &script, Time time)
{
    return script.event(EventType::TurnError, time);
}

// I looked at the session in the agent's app at `time`, when it had come to `until`.
Event seen(Script &script, Time time, Time until)
{
    Event made = script.event(EventType::Seen, time);
    made.seenUntil = until;
    return made;
}

SessionMark look(const Script &script, Time until, Time at)
{
    SessionMark mark{script.key(), Kind::Seen, false, std::nullopt, at};
    mark.seenUntil = until;
    return mark;
}

Time unseen(TestBoard &board, const Script &script)
{
    return board->session(script.key()).unseenSince;
}

Time seenUntil(TestBoard &board, const Script &script)
{
    for (const Store::StoredSession &session : board.store().sessions()) {
        if (session.id == script.key())
            return session.seen.value_or(Store::Seen()).until;
    }
    return kNoTime;
}

// As they arrive on the other side.
QList<SessionMark> sent(const QList<SessionMark> &marks)
{
    QList<SessionMark> read;
    for (const SessionMark &mark : marks) {
        QString error;
        read += SessionMark::fromJson(mark.toJson(), &error);
        if (!error.isEmpty())
            qFatal("%s", qPrintable(error));
    }
    return read;
}

// Events of a turn that failed, after which the agent went on by itself: news until I look.
QList<Event> failure(Script &script, Time time)
{
    return {own(script, time - 1s), failed(script, time), own(script, time + 1s)};
}

} // namespace

// A primary and the secondary of the laptop, whose sessions both have.
class Pair
{
public:
    TestBoard primary{withoutNewsLimit()};
    TestBoard secondary{withoutNewsLimit()};

    void setTime(Time time)
    {
        primary.setTime(time);
        secondary.setTime(time);
    }
    void apply(const QList<Event> &events)
    {
        primary->apply(events);
        secondary->apply(events);
    }

    // What PrimaryMarks does in one. Gives how many marks went between them.
    qsizetype round()
    {
        const QList<SessionMark> pending = secondary->pendingMarks(kLaptop);
        if (!pending.isEmpty()) {
            const QStringList unknown = primary->takeSecondaryMarks(sent(pending), kLaptop);
            secondary->acknowledgeMarks(pending, unknown);
        }
        const Board::MarksPage page = primary->marksAfter(secondary->marksFetched(), kLaptop);
        secondary->takePrimaryMarks(sent(page.marks), page.newest, kLaptop);
        return pending.size() + page.marks.size();
    }
};

// That I looked at a session, between a primary and its secondary (docs/protocol.md, "Marks").
class SeenMarksTest : public QObject
{
    Q_OBJECT

private slots:
    void onlyMyOwnLooksAreMarks();
    void theLaterLookCounts();
    void theSideThatIsBehindGetsIt();
    void aSessionThatIsNotKnownYet();
    void hidesNothingThatComesLater();
    void manyLooksWhileOffline();
    void theSameLookAsAnEvent();
    void staysAfterARestart();
    void aLookWhileItIsSent();
    void theArchiveAndSettingAside_data();
    void theArchiveAndSettingAside();
    void endsTheSameInAnyOrder();
    void neverOfAnotherComputer();
    void skipsAClockThatIsFarAhead();
    void waitsThirtyDaysAtMost();
    void keepsNoSessionFromBeingDeleted();
    void goesToANewPrimary_data();
    void goesToANewPrimary();
    void staysOnTheNewPrimary();
};

void SeenMarksTest::onlyMyOwnLooksAreMarks()
{
    TestBoard board(withoutNewsLimit());
    Script s(u"s1"_s);
    board.setTime(kNoon + 10min);
    board->apply({s.turn(kNoon)});
    board->apply(failure(s, kNoon + 1min));
    const QSignalSpy looks(&*board, &Board::lookMade);
    const QSignalSpy marks(&*board, &Board::markMade);
    // Both collectors have these by themselves.
    board->apply({seen(s, kNoon + 2min, kNoon + 1min), s.turn(kNoon + 3min)});
    QCOMPARE(unseen(board, s), kNoTime);
    QVERIFY(board->pendingMarks(kLaptop).isEmpty());
    QVERIFY(board->marksAfter(0, kLaptop).marks.isEmpty());

    board->apply(failure(s, kNoon + 5min));
    board->handleNoticesOf(s.key());
    const QList<SessionMark> made{look(s, kNoon + 5min + 1s, kNoon + 10min)};
    QCOMPARE(board->pendingMarks(kLaptop), made);
    QCOMPARE(board->marksAfter(0, kLaptop).marks, made);
    QCOMPARE(board->marksAfter(0, kLaptop).newest, 1);
    QCOMPARE(looks.count(), 1);
    // A second one says nothing more, and nor does one at a session that is not there.
    board.setTime(kNoon + 11min);
    board->handleNoticesOf(s.key());
    board->handleNoticesOf(u"claude:other"_s);
    QCOMPARE(board->pendingMarks(kLaptop), made);
    QCOMPARE(board->marksAfter(0, kLaptop).newest, 1);
    QCOMPARE(looks.count(), 1);
    QCOMPARE(marks.count(), 0);

    // Setting it aside is a look too, and taking that back is none.
    board->apply({s.ask(kNoon + 11min, u"May I?"_s)});
    board->setAside(s.key(), board->session(s.key()).wait);
    QCOMPARE(board->pendingMarks(kLaptop), (QList{look(s, kNoon + 11min, kNoon + 11min)}));
    board->setAside(s.key(), {});
    QCOMPARE(looks.count(), 2);
}

void SeenMarksTest::theLaterLookCounts()
{
    for (const bool isPrimaryLater : {true, false}) {
        Pair pair;
        Script s(u"s1"_s);
        pair.setTime(kNoon + 10min);
        pair.apply({s.turn(kNoon)});
        pair.apply(failure(s, kNoon + 1min));
        // The earlier look is the one made last, so that its time does not decide.
        TestBoard &later = isPrimaryLater ? pair.primary : pair.secondary;
        TestBoard &earlier = isPrimaryLater ? pair.secondary : pair.primary;
        const QList<Event> more = failure(s, kNoon + 5min);
        later->apply(more);
        later->handleNoticesOf(s.key());
        earlier.setTime(kNoon + 11min);
        earlier->handleNoticesOf(s.key());
        earlier->apply(more);
        QCOMPARE(unseen(later, s), kNoTime);
        QCOMPARE(unseen(earlier, s), kNoon + 5min);

        QVERIFY(pair.round() > 0);
        QCOMPARE(unseen(later, s), kNoTime);
        QCOMPARE(unseen(earlier, s), kNoTime);
        QCOMPARE(seenUntil(later, s), kNoon + 5min + 1s);
        QCOMPARE(seenUntil(earlier, s), kNoon + 5min + 1s);
        // Nothing is left to say.
        QCOMPARE(pair.round(), 0);
    }
}

// What one side has by an event alone is no mark. The other gets it when it shows that it is
// behind, as when it lost that event.
void SeenMarksTest::theSideThatIsBehindGetsIt()
{
    for (const bool isPrimaryBehind : {true, false}) {
        Pair pair;
        Script s(u"s1"_s);
        pair.setTime(kNoon + 10min);
        pair.apply({s.turn(kNoon)});
        pair.apply(failure(s, kNoon + 1min));
        TestBoard &behind = isPrimaryBehind ? pair.primary : pair.secondary;
        TestBoard &ahead = isPrimaryBehind ? pair.secondary : pair.primary;
        behind->handleNoticesOf(s.key());
        pair.apply(failure(s, kNoon + 5min));
        ahead->apply({seen(s, kNoon + 6min, kNoon + 5min)});
        int rounds = 0;
        while (pair.round() > 0)
            QVERIFY(++rounds <= 2);
        QCOMPARE(seenUntil(ahead, s), kNoon + 5min);
        QCOMPARE(seenUntil(behind, s), kNoon + 5min);
        QCOMPARE(unseen(behind, s), kNoTime);
    }
}

void SeenMarksTest::aSessionThatIsNotKnownYet()
{
    Pair pair;
    Script s(u"s1"_s);
    pair.setTime(kNoon + 10min);
    QList<Event> events{s.turn(kNoon)};
    events += failure(s, kNoon + 1min);
    pair.secondary->apply(events);
    pair.secondary->handleNoticesOf(s.key());
    // It waits, also over a restart.
    QCOMPARE(pair.round(), 1);
    QVERIFY(pair.primary->sessions(true).isEmpty());
    pair.secondary.reopen();
    QCOMPARE(pair.round(), 1);
    pair.primary->apply(events);
    QCOMPARE(unseen(pair.primary, s), kNoon + 1min);
    QCOMPARE(pair.round(), 1);
    QCOMPARE(unseen(pair.primary, s), kNoTime);
    QCOMPARE(pair.round(), 0);

    // One that the secondary does not have is passed over.
    Script old(u"s2"_s);
    pair.primary->apply({old.turn(kNoon)});
    pair.primary->apply(failure(old, kNoon + 1min));
    pair.primary->handleNoticesOf(old.key());
    QCOMPARE(pair.round(), 1);
    QCOMPARE(pair.secondary->sessions(true).size(), 1);
    QCOMPARE(pair.round(), 0);
}

// The primary has less of the session than I saw. What it gets then I have seen, but not what came
// after my look.
void SeenMarksTest::hidesNothingThatComesLater()
{
    Pair pair;
    Script s(u"s1"_s);
    pair.setTime(kNoon + 10min);
    pair.apply({s.turn(kNoon)});
    const QList<Event> seenThere = failure(s, kNoon + 1min);
    const QList<Event> after = failure(s, kNoon + 5min);
    pair.secondary->apply(seenThere);
    pair.secondary->handleNoticesOf(s.key());
    pair.round();
    QCOMPARE(unseen(pair.primary, s), kNoTime);
    pair.primary->apply(seenThere);
    QCOMPARE(unseen(pair.primary, s), kNoTime);
    pair.apply(after);
    QCOMPARE(unseen(pair.primary, s), kNoon + 5min);
    QCOMPARE(unseen(pair.secondary, s), kNoon + 5min);
}

// One mark for each session, however often I looked, and one change here to tell.
void SeenMarksTest::manyLooksWhileOffline()
{
    Pair pair;
    Script a(u"s1"_s), b(u"s2"_s);
    pair.setTime(kNoon);
    pair.apply({a.turn(kNoon), b.turn(kNoon)});
    for (int i = 1; i <= 5; ++i) {
        const Time time = kNoon + i * 10min;
        pair.setTime(time);
        for (Script *s : {&a, &b}) {
            pair.apply(failure(*s, time - 1min));
            pair.secondary->handleNoticesOf(s->key());
        }
    }
    const QSignalSpy changed(&*pair.primary, &Board::sessionsChanged);
    QCOMPARE(pair.round(), 2);
    QCOMPARE(changed.count(), 1);
    QCOMPARE(unseen(pair.primary, a), kNoTime);
    QCOMPARE(unseen(pair.primary, b), kNoTime);
    QCOMPARE(pair.round(), 0);
}

void SeenMarksTest::theSameLookAsAnEvent()
{
    // Of the event, and of the mark, which comes first.
    for (const bool isEventFirst : {true, false}) {
        Pair pair;
        Script s(u"s1"_s);
        pair.setTime(kNoon + 10min);
        pair.apply({s.turn(kNoon), failed(s, kNoon + 1min)});
        const Event event = seen(s, kNoon + 2min, kNoon + 1min);
        pair.secondary->handleNoticesOf(s.key());
        if (isEventFirst)
            pair.apply({event});
        const QSignalSpy changed(&*pair.primary, &Board::sessionsChanged);
        QCOMPARE(pair.round(), 1);
        if (!isEventFirst)
            pair.apply({event});
        QCOMPARE(changed.count(), isEventFirst ? 0 : 1);
        QCOMPARE(seenUntil(pair.primary, s), kNoon + 1min);
        QCOMPARE(seenUntil(pair.secondary, s), kNoon + 1min);
        QCOMPARE(pair.round(), 0);
    }
}

void SeenMarksTest::staysAfterARestart()
{
    Pair pair;
    Script s(u"s1"_s);
    pair.setTime(kNoon + 10min);
    pair.apply({s.turn(kNoon)});
    pair.apply(failure(s, kNoon + 1min));
    pair.secondary->handleNoticesOf(s.key());
    pair.secondary.reopen();
    QCOMPARE(pair.round(), 1);
    QCOMPARE(unseen(pair.primary, s), kNoTime);
    pair.primary.reopen();
    pair.secondary.reopen();
    QCOMPARE(unseen(pair.primary, s), kNoTime);
    QCOMPARE(pair.round(), 0);

    // The same on the primary.
    pair.apply(failure(s, kNoon + 5min));
    pair.primary->handleNoticesOf(s.key());
    pair.primary.reopen();
    QCOMPARE(pair.round(), 1);
    pair.secondary.reopen();
    QCOMPARE(unseen(pair.secondary, s), kNoTime);
    QCOMPARE(pair.round(), 0);
}

void SeenMarksTest::aLookWhileItIsSent()
{
    TestBoard secondary{withoutNewsLimit()};
    Script s(u"s1"_s);
    secondary.setTime(kNoon + 10min);
    secondary->apply({s.turn(kNoon)});
    secondary->handleNoticesOf(s.key());
    const QList<SessionMark> first = secondary->pendingMarks(kLaptop);
    QCOMPARE(first, (QList{look(s, kNoon, kNoon + 10min)}));
    secondary->apply({failed(s, kNoon + 5min)});
    secondary->handleNoticesOf(s.key());
    secondary->acknowledgeMarks(first, {});
    const QList<SessionMark> second{look(s, kNoon + 5min, kNoon + 10min)};
    QCOMPARE(secondary->pendingMarks(kLaptop), second);
    secondary->acknowledgeMarks(second, {});
    QVERIFY(secondary->pendingMarks(kLaptop).isEmpty());
}

void SeenMarksTest::theArchiveAndSettingAside_data()
{
    using Act = std::function<void(Board &, const QString &)>;
    QTest::addColumn<Act>("act");
    QTest::newRow("back from the archive") << Act([](Board &board, const QString &id) {
        board.setArchived(id, true);
        board.setArchived(id, false);
    });
    QTest::newRow("set aside") << Act(
        [](Board &board, const QString &id) { board.setAside(id, board.session(id).wait); });
    QTest::newRow("on hold") << Act(
        [](Board &board, const QString &id) { board.setAttention(id, u"on_hold"_s, {}); });
    QTest::newRow("opened") << Act(
        [](Board &board, const QString &id) { board.handleNoticesOf(id); });
}

// Each does something of its own, and is a look, which goes beside it as a mark of its own.
void SeenMarksTest::theArchiveAndSettingAside()
{
    QFETCH(const std::function<void(Board &, const QString &)>, act);
    for (const bool isOnPrimary : {true, false}) {
        Pair pair;
        Script s(u"s1"_s);
        pair.setTime(kNoon + 10min);
        pair.apply({s.turn(kNoon)});
        pair.apply(failure(s, kNoon + 1min));
        pair.apply({s.ask(kNoon + 2min, u"May I?"_s, u"a1"_s)});
        TestBoard &here = isOnPrimary ? pair.primary : pair.secondary;
        TestBoard &there = isOnPrimary ? pair.secondary : pair.primary;
        act(*here, s.key());
        QCOMPARE(unseen(there, s), kNoon + 1min);
        pair.round();
        for (TestBoard *board : {&here, &there}) {
            QCOMPARE(unseen(*board, s), kNoTime);
            QVERIFY(!(*board)->session(s.key()).archived);
        }
        QCOMPARE(pair.round(), 0);
        // The next question is new on both.
        pair.apply({s.ask(kNoon + 9min, u"And I?"_s, u"a2"_s)});
        QCOMPARE(unseen(here, s), kNoon + 9min);
        QCOMPARE(unseen(there, s), kNoon + 9min);
    }
}

// Events and looks in both apps, late events, restarts and rounds that the primary does not hear or
// whose answer is lost.
void SeenMarksTest::endsTheSameInAnyOrder()
{
    int compared = 0;
    for (quint32 seed = 1; seed <= 60; ++seed) {
        QRandomGenerator random(seed);
        Pair pair;
        Script a(u"s1"_s), b(u"s2"_s);
        const std::array scripts{&a, &b};
        struct Late {
            TestBoard *board;
            Event event;
        };
        QList<Late> late;
        for (int step = 0; step < 40; ++step) {
            const Time time = kNoon + step * 1min;
            pair.setTime(time);
            Script &s = *scripts.at(random.bounded(2));
            TestBoard &board = random.bounded(2) == 0 ? pair.primary : pair.secondary;
            switch (random.bounded(8)) {
            case 0:
            case 1:
                for (const Event &event : failure(s, time - 2s)) {
                    late.append({&pair.primary, event});
                    late.append({&pair.secondary, event});
                }
                break;
            case 2: {
                const Event event = seen(s, time, time - random.bounded(120) * 1s);
                late.append({&pair.primary, event});
                late.append({&pair.secondary, event});
                break;
            }
            case 3:
            case 4:
                board->handleNoticesOf(s.key());
                break;
            case 5:
                if (random.bounded(4) == 0)
                    board.reopen();
                break;
            case 6: // the answer is lost
                pair.primary->takeSecondaryMarks(sent(pair.secondary->pendingMarks(kLaptop)),
                                                 kLaptop);
                break;
            default:
                pair.round();
            }
            // Each side gets what the watcher sent in its order, some of it later.
            for (TestBoard *side : {&pair.primary, &pair.secondary}) {
                if (random.bounded(3) == 0)
                    continue;
                for (auto it = late.begin(); it != late.end();) {
                    if (it->board != side) {
                        ++it;
                        continue;
                    }
                    (*side)->apply({it->event});
                    it = late.erase(it);
                }
            }
        }
        for (const Late &last : std::as_const(late))
            (*last.board)->apply({last.event});
        int rounds = 0;
        while (pair.round() > 0)
            QVERIFY2(++rounds <= 2, qPrintable(QString::number(seed)));
        for (const Script *s : scripts) {
            if (!isSet(seenUntil(pair.secondary, *s)) && !isSet(seenUntil(pair.primary, *s)))
                continue; // it never began
            ++compared;
            QVERIFY2(seenUntil(pair.primary, *s) == seenUntil(pair.secondary, *s),
                     qPrintable(QString::number(seed)));
            QCOMPARE(unseen(pair.primary, *s), unseen(pair.secondary, *s));
        }
    }
    QVERIFY(compared > 100);
}

void SeenMarksTest::neverOfAnotherComputer()
{
    Pair pair;
    Script desk(u"s1"_s), sameName(u"s2"_s);
    pair.setTime(kNoon + 10min);
    const auto ofTheDesk = [](QList<Event> events) {
        for (Event &event : events)
            event.machine = u"desk"_s;
        return events;
    };
    const QList<Event> onDesk =
        ofTheDesk(QList<Event>{desk.turn(kNoon)} + failure(desk, kNoon + 1min));
    QList<Event> other{sameName.turn(kNoon)};
    other += failure(sameName, kNoon + 1min);
    pair.apply(onDesk);
    // Another computer that has the laptop's name and reports to its secondary too.
    pair.primary->apply(other);
    pair.secondary->apply(other, {.machine = 2, .name = kLaptop, .isOtherComputer = true});

    pair.secondary->handleNoticesOf(desk.key());
    pair.secondary->handleNoticesOf(sameName.key());
    QCOMPARE(pair.round(), 0);
    pair.primary->apply(ofTheDesk(failure(desk, kNoon + 5min)));
    // Nor are they taken, whoever sends them.
    pair.primary->takeSecondaryMarks({look(desk, kNoon + 5min, kNoon + 6min)}, kLaptop);
    QCOMPARE(unseen(pair.primary, desk), kNoon + 1min);
    pair.secondary->apply(failure(sameName, kNoon + 5min),
                          {.machine = 2, .name = kLaptop, .isOtherComputer = true});
    pair.secondary->takePrimaryMarks({look(sameName, kNoon + 5min, kNoon + 6min)}, 9, kLaptop);
    QCOMPARE(unseen(pair.secondary, sameName), kNoon + 5min);
}

// Such an event counts with the time it arrived, so the time that the look names is of nothing
// here, and would hide what is yet to come.
void SeenMarksTest::skipsAClockThatIsFarAhead()
{
    Pair pair;
    Script s(u"s1"_s);
    const Time ahead = kNoon + 2h; // the laptop's clock
    pair.primary.setTime(kNoon);
    pair.secondary.setTime(ahead);
    pair.apply({s.turn(ahead), failed(s, ahead + 1s)});
    pair.secondary->handleNoticesOf(s.key());
    QCOMPARE(pair.round(), 1);
    QVERIFY(isSet(unseen(pair.primary, s)));
    QCOMPARE(pair.round(), 0);
    // Nor is there no end to it when the primary has a look of its own.
    pair.primary->handleNoticesOf(s.key());
    pair.round();
    pair.round();
    QCOMPARE(pair.round(), 0);
    pair.primary.setTime(kNoon + 1min);
    pair.apply(failure(s, ahead + 1min));
    QVERIFY(isSet(unseen(pair.primary, s)));
}

void SeenMarksTest::waitsThirtyDaysAtMost()
{
    TestBoard secondary{withoutNewsLimit()};
    Script s(u"s1"_s), later(u"s2"_s);
    secondary->apply({s.turn(kNoon), later.turn(kNoon)});
    secondary->handleNoticesOf(s.key());
    const QList<SessionMark> made{look(s, kNoon, kNoon)};
    secondary.setTime(kNoon + Board::kMarkWait);
    secondary->acknowledgeMarks(made, {s.key()});
    QCOMPARE(secondary->pendingMarks(kLaptop), made);
    // An older one is sent once all the same, as a level is, and then no more.
    secondary.setTime(kNoon + Board::kMarkWait + 1ms);
    QCOMPARE(secondary->pendingMarks(kLaptop), made);
    secondary->acknowledgeMarks(made, {s.key()});
    QVERIFY(secondary->pendingMarks(kLaptop).isEmpty());
    secondary.reopen();
    QVERIFY(secondary->pendingMarks(kLaptop).isEmpty());
}

// docs/collector.md, "Old sessions": a look at one that is due to go does not hold it back.
void SeenMarksTest::keepsNoSessionFromBeingDeleted()
{
    TestBoard board(withoutNewsLimit());
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon), s.end(kNoon + 1min)});
    const auto keep = Rules().sessionsKeptFor();
    board.setTime(kNoon + keep - 1h);
    board->tick();
    QVERIFY(board->session(s.key()).archived);
    board->handleNoticesOf(s.key());
    QCOMPARE(board->pendingMarks(kLaptop).size(), 1);
    board.setTime(kNoon + keep + 1h);
    while (board->prune()) {
    }
    QVERIFY(board->sessions(true).isEmpty());
}

void SeenMarksTest::goesToANewPrimary_data()
{
    QTest::addColumn<bool>("isNoted");
    QTest::newRow("the move was noted") << true;
    QTest::newRow("only its first copy tells") << false;
}

// docs/protocol.md, "The secondaries move": the new primary had the computer's sessions already, as
// it takes other computers, and not my looks at them, which the old one has taken.
void SeenMarksTest::goesToANewPrimary()
{
    QFETCH(const bool, isNoted);
    Pair pair;
    Script opened(u"s1"_s), inTheApp(u"s2"_s), left(u"s3"_s), old(u"s4"_s);
    pair.setTime(kNoon + 10min);
    TestBoard next(withoutNewsLimit());
    next.setTime(kNoon + 10min);
    pair.secondary->takeCopy({}, {}, {}, u"home"_s, [] {});
    for (Script *s : {&opened, &inTheApp, &left, &old}) {
        QList<Event> events{s->turn(kNoon)};
        events += failure(*s, kNoon + 1min);
        pair.apply(events);
        next->apply(events, {.machine = 1, .name = kLaptop, .isOtherComputer = true});
    }
    pair.primary->handleNoticesOf(opened.key());
    pair.secondary->handleNoticesOf(old.key());
    pair.apply({seen(inTheApp, kNoon + 2min, kNoon + 1min)});
    pair.secondary->setArchived(old.key(), true);
    while (pair.round() > 0) {
    }
    QVERIFY(pair.secondary->pendingMarks(kLaptop).isEmpty());

    if (isNoted)
        pair.secondary->followCopy(u"home"_s, u"next"_s);
    pair.secondary->takeCopy({}, {}, {}, u"next"_s, [] {});
    pair.secondary.reopen();
    // Not the archived one, which shows no news.
    const QList<SessionMark> pending = pair.secondary->pendingMarks(kLaptop);
    QCOMPARE(pending.size(), 2);
    QVERIFY(next->takeSecondaryMarks(sent(pending), kLaptop).isEmpty());
    pair.secondary->acknowledgeMarks(pending, {});
    QCOMPARE(unseen(next, opened), kNoTime);
    QCOMPARE(unseen(next, inTheApp), kNoTime);
    QCOMPARE(unseen(next, left), kNoon + 1min);
    // Once: the next copy from the same one sends nothing again.
    pair.secondary->takeCopy({}, {}, {}, u"next"_s, [] {});
    QVERIFY(pair.secondary->pendingMarks(kLaptop).isEmpty());
}

// docs/one-app.md, "When the primary is gone for good".
void SeenMarksTest::staysOnTheNewPrimary()
{
    TestBoard secondary{withoutNewsLimit()};
    Script s(u"s1"_s), left(u"s2"_s);
    secondary.setTime(kNoon + 10min);
    secondary->takeCopy({}, {}, {}, u"home"_s, [] {});
    for (Script *script : {&s, &left}) {
        secondary->apply({script->turn(kNoon)});
        secondary->apply(failure(*script, kNoon + 1min));
    }
    secondary->handleNoticesOf(s.key());
    QVERIFY(secondary->leaveCopy());
    for (int opened = 0; opened < 2; ++opened) {
        QVERIFY(secondary->pendingMarks(kLaptop).isEmpty());
        QCOMPARE(unseen(secondary, s), kNoTime);
        QCOMPARE(unseen(secondary, left), kNoon + 1min);
        secondary.reopen();
    }
}

QTEST_GUILESS_MAIN(SeenMarksTest)
#include "tst_seenmarks.moc"
