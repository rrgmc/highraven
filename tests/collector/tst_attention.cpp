#include "ForgeRig.h"

#include <QSignalSpy>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

using Kind = SessionStatus::Kind;

namespace
{

const QString kPriority = u"priority"_s;
const QString kNormal = u"normal"_s;
const QString kOnHold = u"on_hold"_s;
const QString kMuted = u"muted"_s;
const QString kFavorite = u"favorite"_s;

// A table with rows that only this test has. They must work in full with no other change.
AttentionTable ownTable()
{
    using Notify = AttentionLevel::Notify;
    AttentionTable table = AttentionTable::builtIn();
    table.levels.append({.choice = {.id = u"trouble_only"_s,
                                    .name = u"Trouble Only"_s,
                                    .about = u"For this test."_s,
                                    .icon = u"lucide:flag"_s},
                         .questions = Notify::Silent,
                         .errors = Notify::Always,
                         .stuck = Notify::Always,
                         .trouble = Notify::Always,
                         .goodNews = Notify::Silent,
                         .counts = AttentionLevel::Counts::New,
                         .open = AttentionLevel::Open::LeftOut,
                         .isDimmed = true,
                         .isKept = false,
                         .ends = AttentionLevel::Ends::Never});
    table.switches.append({.choice = {.id = u"pinned"_s,
                                      .name = u"Pinned"_s,
                                      .about = u"For this test."_s,
                                      .icon = u"lucide:infinity"_s},
                           .isKept = true});
    table.switches.append({.choice = {.id = u"plain"_s, .name = u"Plain"_s}});
    return table;
}

const QStringList kKinds{u"needs_input"_s, u"may_need_input"_s, u"error"_s,
                         u"stuck"_s,       u"pr_blocked"_s,     u"ci_failed"_s,
                         u"not_landed"_s,  u"ready_to_merge"_s, u"pr_merged"_s,
                         u"all_merged"_s,  u"tag_passed"_s,     u"pushed"_s};

NoticeRules allOn()
{
    NoticeRules rules;
    rules.error = rules.stuck = rules.ciFailed = rules.prMerged = rules.notLanded = rules.pushed =
        true;
    return rules;
}

NoticeRules allOff()
{
    NoticeRules rules;
    rules.needsInput = rules.mayNeedInput = rules.prBlocked = rules.readyToMerge = rules.allMerged =
        rules.tagPassed = false;
    return rules;
}

NoticeRules only(const QString &kind)
{
    NoticeRules rules = allOff();
    // A guess is told only with the questions, and a failed check in place of a blocked pull.
    rules.needsInput = kind == "needs_input"_L1 || kind == "may_need_input"_L1;
    rules.mayNeedInput = kind == "may_need_input"_L1;
    rules.error = kind == "error"_L1;
    rules.stuck = kind == "stuck"_L1;
    rules.prBlocked = kind == "pr_blocked"_L1;
    rules.ciFailed = kind == "ci_failed"_L1;
    rules.notLanded = kind == "not_landed"_L1;
    rules.readyToMerge = kind == "ready_to_merge"_L1;
    rules.prMerged = kind == "pr_merged"_L1;
    rules.allMerged = kind == "all_merged"_L1;
    rules.tagPassed = kind == "tag_passed"_L1;
    rules.pushed = kind == "pushed"_L1;
    return rules;
}

void set(TestBoard &board, const Script &script, const QString &level,
         const std::optional<QString> &note = {})
{
    board->setAttention(script.key(), level, note);
}

void tickAt(TestBoard &board, Time time)
{
    board.setTime(time);
    board->tick();
}

Session sessionOf(TestBoard &board, const Script &script)
{
    return board->session(script.key());
}

Kind statusOf(TestBoard &board, const Script &script)
{
    return sessionOf(board, script).status.kind;
}

// The level in force: the default one has no name here.
QString levelOf(TestBoard &board, const Script &script)
{
    const Session session = sessionOf(board, script);
    return session.attention ? session.attention->level : QString();
}

QStringList kindsIn(TestBoard &board)
{
    QStringList kinds;
    const QList<Notice> notices = board->noticesAfter(0);
    for (const Notice &notice : notices)
        kinds.append(notice.kind);
    return kinds;
}

} // namespace

// How much a session may disturb me (docs/collector.md, "Attention").
class AttentionTest : public QObject
{
    Q_OBJECT

private slots:
    void offersTheLevelsAndTheSwitches();
    void isSaidOfTheSession();
    void keepsAndChangesTheNote();
    void refusesWhatItDoesNotKnow();
    void notifies_data();
    void notifies();
    void endsAtMyNextPrompt_data();
    void endsAtMyNextPrompt();
    void endsAtNothingElse();
    void aLatePromptFromBeforeEndsNothing();
    void aLatePromptFromAfterEndsIt();
    void aClockThatIsAheadEndsNothingAtOnce();
    void whatIsOpenWhenItIsSet_data();
    void whatIsOpenWhenItIsSet();
    void aNewQuestionOnHold();
    void aQuestionAskedMeanwhile();
    void stuckNeverCountsOnHold();
    void anOpenQuestionCountsAgainAtTheEnd();
    void whatWasSilencedIsNotToldLater();
    void takesBackAlsoWhatOnHoldSetAside();
    void setAsideStaysBesideIt();
    void goodNewsComesThroughOnHold();
    void tellsOfTheMergeAfterTheEnd();
    void troubleOnHoldIsNotToldLater();
    void handlesOnlyWhatIsSilenced();
    void aNoteHandlesNothing();
    void staysAfterARestart();
    void outlivesTheLog();
    void staysThroughNewRules();
    void keepsALevelOfANewerVersion();
    void isNotArchivedByTheClock();
    void isArchivedByHand();
    void anEmptyOneStaysToo();
    void isNotStaleWhileItRests();
    void switchesAreSetByName();
    void aSwitchKeepsIt();
    void aSwitchBringsUpNothingOld();
    void aFavoriteIsOnlyKept();
};

void AttentionTest::offersTheLevelsAndTheSwitches()
{
    // The menu of iOS cuts what is longer than three lines.
    constexpr qsizetype kLongest = 65;
    const AttentionTable table = AttentionTable::builtIn();
    const AttentionChoices choices = table.choices();
    QStringList names;
    for (const AttentionChoice &one : choices.levels + choices.switches) {
        names.append(one.name);
        QVERIFY2(!one.id.isEmpty() && one.about.endsWith(u'.') && one.about.size() <= kLongest &&
                     one.icon.startsWith("lucide:"_L1),
                 qPrintable(one.name));
    }
    QCOMPARE(names, (QStringList{u"Priority"_s, u"Normal"_s, u"On Hold"_s, u"Muted"_s, u"Ongoing"_s,
                                 u"Favorite"_s}));
    // A favorite is kept, as an ongoing one is.
    const AttentionSwitch *favorite = table.switchOf(kFavorite);
    QVERIFY(favorite && favorite->isKept);
    QCOMPARE(table.defaultLevel().choice.id, kNormal);
    QCOMPARE(
        std::ranges::count_if(table.levels, [](const auto &one) { return one.choice.isDefault; }),
        1);
}

void AttentionTest::isSaidOfTheSession()
{
    TestBoard board;
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon)});
    QVERIFY(!sessionOf(board, s).attention);
    const QSignalSpy changed(&*board, &Board::sessionsChanged);
    board.setTime(kNoon + 1min);
    set(board, s, kMuted, u" Waits for \n the  vendor "_s);
    QCOMPARE(changed.count(), 1);
    const auto said = sessionOf(board, s).attention;
    QVERIFY(said.has_value());
    QCOMPARE(said->level, kMuted);
    QCOMPARE(said->note, u"Waits for the vendor"_s);
    QCOMPARE(said->since, kNoon + 1min);
    QVERIFY(said->dimmed && said->held && !said->counts);
    // Also in the list.
    QCOMPARE(board->sessions(false).first().attention->level, kMuted);
    set(board, s, kOnHold);
    QVERIFY(!sessionOf(board, s).attention->dimmed && sessionOf(board, s).attention->held);
    QCOMPARE(sessionOf(board, s).attention->note, QString()); // that was of the other level
    set(board, s, kNormal);
    QVERIFY(!sessionOf(board, s).attention);
    QCOMPARE(changed.count(), 3);
    set(board, s, kNormal);
    QCOMPARE(changed.count(), 3);
}

void AttentionTest::keepsAndChangesTheNote()
{
    TestBoard board;
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon)});
    set(board, s, kOnHold, u"The vendor"_s);
    tickAt(board, kNoon + 1h);
    const QSignalSpy changed(&*board, &Board::sessionsChanged);
    set(board, s, kOnHold);
    set(board, s, kOnHold, u"The vendor"_s);
    QCOMPARE(changed.count(), 0);
    QCOMPARE(sessionOf(board, s).attention->note, u"The vendor"_s);
    set(board, s, kOnHold, u"The other vendor"_s);
    QCOMPARE(sessionOf(board, s).attention->note, u"The other vendor"_s);
    QCOMPARE(sessionOf(board, s).attention->since, kNoon); // it is held since then
    set(board, s, kOnHold, u""_s);
    QCOMPARE(sessionOf(board, s).attention->note, QString());
    QCOMPARE(changed.count(), 2);
}

void AttentionTest::refusesWhatItDoesNotKnow()
{
    TestBoard board;
    board.startOver(ownTable());
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon)});
    const auto refused = [](const auto &call) {
        try {
            call();
        } catch (const RequestError &error) {
            return std::optional(error.kind());
        }
        return std::optional<RequestError::Kind>();
    };
    using Refusal = RequestError::Kind;
    QVERIFY(refused([&] { set(board, s, u"loud"_s); }) == Refusal::Invalid);
    QVERIFY(refused([&] { set(board, s, {}); }) == Refusal::Invalid);
    QVERIFY(refused([&] { set(board, s, kOnHold, QString(201, u'x')); }) == Refusal::Invalid);
    QVERIFY(refused([&] { set(board, s, kNormal, u"Why"_s); }) == Refusal::Invalid);
    QVERIFY(refused([&] { board->setAttention(u"claude:none"_s, kMuted, {}); }) ==
            Refusal::NotFound);
    QVERIFY(refused([&] { board->setSwitches(u"claude:none"_s, {{u"pinned"_s, true}}); }) ==
            Refusal::NotFound);
    // None of them, when one is wrong.
    QVERIFY(refused([&] {
                board->setSwitches(s.key(), {{u"pinned"_s, true}, {u"what"_s, true}});
            }) == Refusal::Invalid);
    QVERIFY(!sessionOf(board, s).attention && sessionOf(board, s).switches.isEmpty());
    set(board, s, kOnHold, QString(200, u'x'));
    QCOMPARE(sessionOf(board, s).attention->note.size(), 200);
}

// Every level against every kind, with the kind on and off in the settings. A favorite is told of
// as a session that I said nothing of.
void AttentionTest::notifies_data()
{
    QTest::addColumn<QString>("level");
    QTest::addColumn<QString>("kind");
    QTest::addColumn<bool>("isOn");
    QTest::addColumn<bool>("isTold");
    QTest::addColumn<bool>("isFavorite");
    const QStringList questions{u"needs_input"_s, u"may_need_input"_s};
    const QStringList good{u"ready_to_merge"_s, u"pr_merged"_s, u"all_merged"_s, u"tag_passed"_s,
                           u"pushed"_s};
    const QStringList trouble{u"pr_blocked"_s, u"ci_failed"_s, u"not_landed"_s};
    const QStringList wait{u"error"_s, u"stuck"_s};
    const QHash<QString, QStringList> told{{kPriority, kKinds},
                                           {kNormal, kKinds},
                                           {kOnHold, questions + good + QStringList{u"error"_s}},
                                           {kMuted, {}},
                                           {u"trouble_only"_s, trouble + wait}};
    const QHash<QString, QStringList> always{{kPriority, questions + wait},
                                             {u"trouble_only"_s, trouble + wait}};
    for (const QString &level : {kPriority, kNormal, kOnHold, kMuted, u"trouble_only"_s}) {
        for (const QString &kind : kKinds) {
            QTest::addRow("%s, %s", qPrintable(level), qPrintable(kind))
                << level << kind << true << told.value(level).contains(kind) << false;
            QTest::addRow("%s, %s, off", qPrintable(level), qPrintable(kind))
                << level << kind << false << always.value(level).contains(kind) << false;
        }
    }
    for (const QString &kind : kKinds) {
        for (const bool isOn : {true, false}) {
            QTest::addRow("favorite, %s%s", qPrintable(kind), isOn ? "" : ", off")
                << kNormal << kind << isOn << isOn << true;
        }
    }
}

void AttentionTest::notifies()
{
    QFETCH(const QString, level);
    QFETCH(const QString, kind);
    QFETCH(const bool, isOn);
    QFETCH(const bool, isTold);
    QFETCH(const bool, isFavorite);
    ForgeRig rig;
    rig.notices = isOn ? only(kind) : allOff();
    rig.board.setAttentionTable(ownTable());
    rig.startOver();
    TestBoard &board = rig.board;
    FakeGitHub::Repository &shop = rig.shop();
    const auto pass = [&](std::chrono::minutes time) {
        for (auto passed = 0min; passed < time; passed += 1min) {
            rig.itemsAfter(1min);
            board->tick();
        }
    };

    Script s(u"s1"_s);
    const bool isTag = kind == "tag_passed"_L1;
    const bool isOnMain = isTag || kind == "pushed"_L1;
    const bool hasPull = !isOnMain && kind != "not_landed"_L1;
    shop.commits[kNextSha] = {isTag ? FakeGitHub::running(u"test"_s, board.time())
                                    : FakeGitHub::passed(u"test"_s)};
    rig.work(s, {hasPull    ? ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)
                 : isOnMain ? ForgeRig::repo(kShop, u"main"_s, kMainSha)
                            : ForgeRig::repo(kShop, u"new"_s, kMainSha)});
    if (hasPull)
        rig.link(s, {kFixUrl});
    if (isTag) {
        shop.tags.insert(u"v1.7.0"_s, kNextSha);
        rig.push(s, {{kShop, u"v1.7.0"_s}});
    }
    rig.poll();
    rig.pass(1s);
    // Not for those that happen at work.
    const bool isAtWork = kind == "stuck"_L1 || kind == "needs_input"_L1 ||
                          kind == "may_need_input"_L1 || kind == "error"_L1;
    if (!isAtWork)
        board->apply({s.turnEnd(board.time())});
    board->tick();
    rig.pass(1s);
    board->setAttention(s.key(), level, {});
    board->setSwitches(s.key(), {{kFavorite, isFavorite}});
    QCOMPARE(kindsIn(board), QStringList());

    if (kind == "needs_input"_L1)
        board->apply({s.ask(board.time(), u"May I?"_s)});
    else if (kind == "may_need_input"_L1)
        board->apply({s.call(board.time())});
    else if (kind == "error"_L1)
        board->apply({s.event(EventType::TurnError, board.time())});
    else if (kind == "pr_blocked"_L1)
        shop.pulls[12].mergeable = u"CONFLICTING"_s;
    else if (kind == "ci_failed"_L1)
        shop.commits[kFixSha] = {FakeGitHub::failed(u"test"_s)};
    else if (kind == "not_landed"_L1)
        rig.work(s, {ForgeRig::repo(kShop, u"new"_s, kNextSha)});
    else if (kind == "ready_to_merge"_L1)
        shop.commits[kFixSha] = {FakeGitHub::passed(u"test"_s)};
    else if (isTag)
        shop.commits[kNextSha] = {FakeGitHub::passed(u"test"_s)};
    else if (kind == "pushed"_L1)
        rig.pushBranch(s, u"main"_s, kMainSha.first(7));
    else if (kind != "stuck"_L1)
        shop.pulls[12].state = u"MERGED"_s;
    if (kind == "not_landed"_L1 || kind == "pushed"_L1) {
        // It worked once more, so the level is set anew after the turn's end, which is no matter
        // of this test.
        rig.pass(1s);
        board->apply({s.turnEnd(board.time())});
        board->setAttention(s.key(), kNormal, {});
        board->setAttention(s.key(), level, {});
    }
    pass(kind == "not_landed"_L1 ? 35min : kind == "stuck"_L1 ? 22min : 6min);
    QCOMPARE(kindsIn(board), isTold ? QStringList{kind} : QStringList());

    // Nor is it told once the level has ended by hand.
    board->setAttention(s.key(), kNormal, {});
    pass(5min);
    QCOMPARE(kindsIn(board).size(), isTold ? 1 : 0);
}

void AttentionTest::endsAtMyNextPrompt_data()
{
    QTest::addColumn<QString>("level");
    QTest::addColumn<bool>("ends");
    QTest::newRow("On Hold") << kOnHold << true;
    QTest::newRow("Muted") << kMuted << true;
    QTest::newRow("Priority") << kPriority << false;
    QTest::newRow("the test's own") << u"trouble_only"_s << false;
}

void AttentionTest::endsAtMyNextPrompt()
{
    QFETCH(const QString, level);
    QFETCH(const bool, ends);
    TestBoard board;
    board.startOver(ownTable());
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon), s.turnEnd(kNoon + 1min)});
    board.setTime(kNoon + 2min);
    set(board, s, level, u"Why"_s);
    board.setTime(kNoon + 3min);
    board->apply({s.turn(kNoon + 3min)});
    QCOMPARE(levelOf(board, s), ends ? QString() : level);
    // The next one starts with nothing of it.
    board->apply({s.ask(kNoon + 4min, u"May I?"_s)});
    tickAt(board, kNoon + 5min);
    QCOMPARE(dependsOnMe(sessionOf(board, s)), true);
    QCOMPARE(kindsIn(board).size(), ends || level == kPriority ? 1 : 0);
    if (ends) {
        set(board, s, level);
        QCOMPARE(sessionOf(board, s).attention->note, QString());
    }
}

// Its own prompts, an answer, a permission that I gave, and all the rest.
void AttentionTest::endsAtNothingElse()
{
    TestBoard board;
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon), s.ask(kNoon + 1s, u"May I?"_s)});
    board.setTime(kNoon + 1min);
    set(board, s, kOnHold);
    Event own = s.turn(kNoon + 5min);
    own.isOwnPrompt = true;
    const QList<Event> events{s.tool(kNoon + 2min),
                              s.summary(kNoon + 3min, u"Did a thing"_s),
                              s.turnEnd(kNoon + 4min),
                              own,
                              s.question(kNoon + 6min, u"Which one?"_s),
                              s.end(kNoon + 7min),
                              s.start(kNoon + 8min, u"resume"_s)};
    for (const Event &event : events) {
        board.setTime(event.time);
        board->apply({event});
        QCOMPARE(levelOf(board, s), kOnHold);
    }
}

void AttentionTest::aLatePromptFromBeforeEndsNothing()
{
    TestBoard board;
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon), s.turnEnd(kNoon + 1min)});
    const Event prompt = s.turn(kNoon + 2min - 1s);
    board.setTime(kNoon + 2min);
    set(board, s, kMuted);
    board.setTime(kNoon + 3min);
    board->apply({prompt});
    QCOMPARE(levelOf(board, s), kMuted);
    board->apply({s.turn(kNoon + 2min + 1ms)});
    QCOMPARE(levelOf(board, s), QString());
}

// It comes behind the question that followed it, and that one was not lost.
void AttentionTest::aLatePromptFromAfterEndsIt()
{
    TestBoard board;
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon), s.turnEnd(kNoon + 1min)});
    board.setTime(kNoon + 2min);
    set(board, s, kMuted);
    const Event prompt = s.turn(kNoon + 3min);
    board.setTime(kNoon + 4min);
    board->apply({s.ask(kNoon + 4min, u"May I?"_s)});
    tickAt(board, kNoon + 5min);
    QCOMPARE(kindsIn(board), QStringList());
    QVERIFY(!dependsOnMe(sessionOf(board, s)));
    board->apply({prompt});
    tickAt(board, kNoon + 6min);
    QCOMPARE(levelOf(board, s), QString());
    QVERIFY(dependsOnMe(sessionOf(board, s)));
    QCOMPARE(kindsIn(board), QStringList{u"needs_input"_s});
}

void AttentionTest::aClockThatIsAheadEndsNothingAtOnce()
{
    TestBoard board;
    Script s(u"s1"_s);
    // The session's computer is 5 minutes ahead of the collector's.
    board->apply({s.turn(kNoon + 5min), s.turnEnd(kNoon + 5min + 10s)});
    board.setTime(kNoon + 1min);
    set(board, s, kOnHold);
    QCOMPARE(levelOf(board, s), kOnHold);
    board->apply({s.tool(kNoon + 6min)});
    QCOMPARE(levelOf(board, s), kOnHold);
    board->apply({s.turn(kNoon + 7min)});
    QCOMPARE(levelOf(board, s), QString());
}

void AttentionTest::whatIsOpenWhenItIsSet_data()
{
    QTest::addColumn<QString>("level");
    QTest::addColumn<Kind>("status");
    QTest::newRow("On Hold") << kOnHold << Kind::SetAside;
    QTest::newRow("Muted") << kMuted << Kind::NeedsYou;
    QTest::newRow("the test's own") << u"trouble_only"_s << Kind::NeedsYou;
}

void AttentionTest::whatIsOpenWhenItIsSet()
{
    QFETCH(const QString, level);
    QFETCH(const Kind, status);
    TestBoard board;
    board.startOver(ownTable());
    Script told(u"s1"_s), untold(u"s2"_s), other(u"s3"_s);
    board->apply({told.turn(kNoon), told.ask(kNoon, u"May I?"_s), other.turn(kNoon),
                  other.ask(kNoon, u"And I?"_s)});
    tickAt(board, kNoon + 1min);
    QCOMPARE(kindsIn(board).size(), 2);
    board->apply({untold.turn(kNoon + 1min), untold.ask(kNoon + 1min, u"May I too?"_s)});

    QSignalSpy handled(&*board, &Board::noticesHandled);
    set(board, told, level);
    set(board, untold, level);
    // On every device, only its own.
    QCOMPARE(handled.count(), 1);
    QCOMPARE(kindsIn(board).size(), 1);
    QCOMPARE(board->noticesAfter(0).first().sessionId, other.key());
    for (const Script &s : {told, untold}) {
        const Session session = sessionOf(board, s);
        QCOMPARE(session.status.kind, status);
        QCOMPARE(session.state, SessionState::NeedsInput); // it is there to answer
        QVERIFY(!session.attention->counts && !dependsOnMe(session));
    }
    QCOMPARE(board->waitingSessions().needInput, QStringList{other.key()});
    tickAt(board, kNoon + 10min);
    QCOMPARE(kindsIn(board).size(), 1);
}

void AttentionTest::aNewQuestionOnHold()
{
    TestBoard board;
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon), s.ask(kNoon, u"May I?"_s, u"a1"_s)});
    set(board, s, kOnHold);
    // The one that is there, once more.
    board->apply({s.ask(kNoon + 1s, u"May I?"_s, u"a1"_s)});
    QVERIFY(!dependsOnMe(sessionOf(board, s)));
    // Of another subagent, while the first still waits.
    board->apply({s.ask(kNoon + 2s, u"And I?"_s, u"a2"_s)});
    QVERIFY(dependsOnMe(sessionOf(board, s)) && sessionOf(board, s).attention->counts);
    QCOMPARE(statusOf(board, s), Kind::NeedsYou);
    QCOMPARE(board->waitingSessions().needInput, QStringList{s.key()});
    board->apply({s.tool(kNoon + 1min), s.event(EventType::TurnError, kNoon + 2min)});
    board.setTime(kNoon + 2min);
    QVERIFY(dependsOnMe(sessionOf(board, s)));
    QCOMPARE(levelOf(board, s), kOnHold);
    // The same words after it went on are a new question.
    board->apply({s.ask(kNoon + 3min, u"May I?"_s)});
    tickAt(board, kNoon + 4min);
    QCOMPARE(kindsIn(board), QStringList{u"needs_input"_s});
}

// It was there before, though it waits for me only once the work beside it is over.
void AttentionTest::aQuestionAskedMeanwhile()
{
    for (const QString &level : {kOnHold, kMuted}) {
        TestBoard board;
        Script s(u"s1"_s);
        board->apply({s.turn(kNoon), s.subagent(EventType::SubagentStart, kNoon + 1s, u"a1"_s),
                      s.questionMeanwhile(kNoon + 2s, u"Later?"_s)});
        board.setTime(kNoon + 1min);
        QCOMPARE(board->waitingSessions().meanwhile, QStringList{s.key()});
        set(board, s, level);
        QCOMPARE(board->waitingSessions(), Board::WaitingSessions());
        board->apply({s.subagent(EventType::SubagentEnd, kNoon + 2min, u"a1"_s)});
        tickAt(board, kNoon + 20min);
        QCOMPARE(sessionOf(board, s).state, SessionState::NeedsInput);
        QVERIFY(!dependsOnMe(sessionOf(board, s)));
        QCOMPARE(kindsIn(board), QStringList());
    }
}

void AttentionTest::stuckNeverCountsOnHold()
{
    TestBoard board;
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon)});
    set(board, s, kOnHold);
    board.setTime(kNoon + 21min);
    QVERIFY(sessionOf(board, s).stuck);
    QVERIFY(!dependsOnMe(sessionOf(board, s)));
    set(board, s, kNormal);
    QVERIFY(dependsOnMe(sessionOf(board, s)));
}

void AttentionTest::anOpenQuestionCountsAgainAtTheEnd()
{
    for (const QString &level : {kOnHold, kMuted}) {
        TestBoard board;
        Script s(u"s1"_s);
        board->apply({s.turn(kNoon), s.ask(kNoon, u"May I?"_s)});
        board.setTime(kNoon + 5s); // before its notice is due
        set(board, s, level);
        set(board, s, kNormal);
        QVERIFY(dependsOnMe(sessionOf(board, s)));
        QCOMPARE(statusOf(board, s), Kind::NeedsYou);
        QCOMPARE(board->waitingSessions().needInput, QStringList{s.key()});
        tickAt(board, kNoon + 10min);
        QCOMPARE(kindsIn(board), QStringList());
        // The next one is told as ever.
        board->apply({s.tool(kNoon + 11min), s.ask(kNoon + 12min, u"And now?"_s)});
        tickAt(board, kNoon + 13min);
        QCOMPARE(kindsIn(board), QStringList{u"needs_input"_s});
    }
}

void AttentionTest::whatWasSilencedIsNotToldLater()
{
    TestBoard board(Rules(), QTimeZone::UTC, allOn());
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon)});
    set(board, s, kMuted);
    board->apply({s.event(EventType::TurnError, kNoon + 1min)});
    tickAt(board, kNoon + 5min);
    QCOMPARE(kindsIn(board), QStringList());
    // Not from one level to another either.
    set(board, s, kOnHold);
    tickAt(board, kNoon + 10min);
    set(board, s, kNormal);
    tickAt(board, kNoon + 15min);
    QCOMPARE(kindsIn(board), QStringList());
    QVERIFY(dependsOnMe(sessionOf(board, s)));
}

// "Take Back" does the same as for one that I set aside myself, and the level stays.
void AttentionTest::takesBackAlsoWhatOnHoldSetAside()
{
    TestBoard board;
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon), s.ask(kNoon, u"May I?"_s)});
    set(board, s, kOnHold);
    QCOMPARE(statusOf(board, s), Kind::SetAside);
    board->setAside(s.key(), {});
    QCOMPARE(statusOf(board, s), Kind::NeedsYou);
    QVERIFY(dependsOnMe(sessionOf(board, s)));
    QCOMPARE(levelOf(board, s), kOnHold);
    tickAt(board, kNoon + 5min);
    QCOMPARE(kindsIn(board), QStringList());
    board.reopen();
    QVERIFY(dependsOnMe(sessionOf(board, s)));
    // And away again.
    board->setAside(s.key(), sessionOf(board, s).wait);
    QVERIFY(!dependsOnMe(sessionOf(board, s)));
}

void AttentionTest::setAsideStaysBesideIt()
{
    TestBoard board;
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon), s.ask(kNoon, u"May I?"_s)});
    board->setAside(s.key(), sessionOf(board, s).wait);
    set(board, s, kMuted);
    set(board, s, kNormal);
    // I had set that one aside by itself.
    QCOMPARE(statusOf(board, s), Kind::SetAside);
}

// The case that On Hold is for.
void AttentionTest::goodNewsComesThroughOnHold()
{
    ForgeRig rig;
    Script s(u"s1"_s);
    rig.work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    rig.poll();
    rig.board->tick(); // the first one takes what is there for seen
    rig.shop().pulls[12].mergeable = u"CONFLICTING"_s;
    rig.pass(1s);
    rig.board->apply({s.turnEnd(rig.board.time())});
    const auto pass = [&](int minutes) {
        for (int i = 0; i < minutes; ++i) {
            rig.itemsAfter(1min);
            rig.board->tick();
        }
    };
    pass(8);
    QCOMPARE(kindsIn(rig.board), QStringList{u"pr_blocked"_s});
    set(rig.board, s, kOnHold);
    QCOMPARE(kindsIn(rig.board), QStringList()); // taken back
    rig.shop().pulls[12].mergeable = u"MERGEABLE"_s;
    rig.shop().commits[kFixSha] = {FakeGitHub::passed(u"test"_s)};
    pass(8);
    QCOMPARE(kindsIn(rig.board), QStringList{u"ready_to_merge"_s});
    // A trouble in between is silent, and the merge is not.
    rig.shop().pulls[12].headSha = kNextSha;
    rig.shop().commits[kNextSha] = {FakeGitHub::failed(u"test"_s)};
    pass(8);
    QCOMPARE(kindsIn(rig.board), QStringList{u"ready_to_merge"_s});
    rig.shop().pulls[12].state = u"MERGED"_s;
    pass(8);
    QCOMPARE(kindsIn(rig.board), (QStringList{u"ready_to_merge"_s, u"all_merged"_s}));
}

// An ended session waits for a review, for days.
void AttentionTest::tellsOfTheMergeAfterTheEnd()
{
    ForgeRig rig;
    Script s(u"s1"_s);
    rig.work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    rig.poll();
    rig.board->tick();
    rig.board->apply({s.end(rig.board.time())});
    set(rig.board, s, kOnHold);
    const auto pass = [&](std::chrono::minutes time) {
        for (auto passed = 0min; passed < time; passed += 5min) {
            rig.itemsAfter(5min);
            rig.board->tick();
        }
    };
    pass(48h);
    QCOMPARE(kindsIn(rig.board), QStringList());
    rig.shop().pulls[12].state = u"MERGED"_s;
    pass(25min);
    QCOMPARE(kindsIn(rig.board), QStringList{u"all_merged"_s});
    QVERIFY(!sessionOf(rig.board, s).archived);
}

void AttentionTest::troubleOnHoldIsNotToldLater()
{
    ForgeRig rig;
    Script s(u"s1"_s);
    rig.work(s, {ForgeRig::repo(kShop, u"fix-login"_s, kFixSha)});
    rig.poll();
    rig.board->tick();
    rig.pass(1s);
    rig.board->apply({s.turnEnd(rig.board.time())});
    const auto pass = [&](int minutes) {
        for (int i = 0; i < minutes; ++i) {
            rig.itemsAfter(1min);
            rig.board->tick();
        }
    };
    pass(2);
    set(rig.board, s, kOnHold);
    rig.shop().pulls[12].mergeable = u"CONFLICTING"_s;
    pass(8);
    QCOMPARE(sessionOf(rig.board, s).work->kind, WorkStatus::Kind::PullBlocked); // it says so
    // My prompt ends the level, and the conflict is still there when the turn is over.
    rig.reopen();
    rig.pass(1s);
    rig.board->apply({s.turn(rig.board.time())});
    QCOMPARE(levelOf(rig.board, s), QString());
    rig.pass(1s);
    rig.board->apply({s.turnEnd(rig.board.time())});
    pass(8);
    QCOMPARE(sessionOf(rig.board, s).work->kind, WorkStatus::Kind::PullBlocked);
    QCOMPARE(kindsIn(rig.board), QStringList());
}

// On Hold leaves the notices of good news, which Muted takes back.
void AttentionTest::handlesOnlyWhatIsSilenced()
{
    TestBoard board;
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon), s.turnEnd(kNoon + 1s)});
    const auto add = [&](const QString &kind) {
        Notice notice;
        notice.time = board.time();
        notice.kind = kind;
        notice.sessionId = s.key();
        notice.waitEventId = kind;
        board->addNotice(notice);
    };
    for (const QString &kind : kKinds)
        add(kind);
    add(u"of_a_newer_version"_s);
    QSignalSpy handled(&*board, &Board::noticesHandled);
    set(board, s, kOnHold);
    QCOMPARE(kindsIn(board), (QStringList{u"ready_to_merge"_s, u"pr_merged"_s, u"all_merged"_s,
                                          u"tag_passed"_s, u"pushed"_s, u"of_a_newer_version"_s}));
    set(board, s, kMuted);
    QCOMPARE(kindsIn(board), QStringList{u"of_a_newer_version"_s});
    QCOMPARE(handled.count(), 2);
    set(board, s, kNormal);
    QCOMPARE(handled.count(), 2);
}

void AttentionTest::aNoteHandlesNothing()
{
    TestBoard board;
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon)});
    set(board, s, kOnHold);
    board->apply({s.ask(kNoon + 1min, u"May I?"_s)});
    tickAt(board, kNoon + 2min);
    QCOMPARE(kindsIn(board).size(), 1);
    set(board, s, kOnHold, u"The vendor"_s);
    QCOMPARE(kindsIn(board).size(), 1);
    QVERIFY(dependsOnMe(sessionOf(board, s)));
}

void AttentionTest::staysAfterARestart()
{
    TestBoard board;
    board.startOver(ownTable());
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon), s.ask(kNoon, u"May I?"_s)});
    set(board, s, kOnHold, u"The vendor"_s);
    board->setSwitches(s.key(), {{u"pinned"_s, true}});
    const Session before = sessionOf(board, s);
    board.reopen();
    QCOMPARE(sessionOf(board, s).attention, before.attention);
    QCOMPARE(sessionOf(board, s).switches, QStringList{u"pinned"_s});
    QCOMPARE(statusOf(board, s), Kind::SetAside);
    tickAt(board, kNoon + 5min);
    QCOMPARE(kindsIn(board), QStringList());
    // My prompt came while the collector was off.
    board->apply({s.turn(kNoon + 1min)});
    board.reopen();
    QCOMPARE(levelOf(board, s), QString());
    QCOMPARE(sessionOf(board, s).switches, QStringList{u"pinned"_s});
}

void AttentionTest::outlivesTheLog()
{
    TestBoard board;
    Script held(u"s1"_s), ended(u"s2"_s);
    board->apply({held.turn(kNoon), held.ask(kNoon + 10s, u"May I?"_s), ended.turn(kNoon)});
    board.setTime(kNoon + 1min);
    set(board, held, kOnHold);
    set(board, ended, kOnHold);
    board->apply({ended.turn(kNoon + 2min)});
    board.setTime(kNoon + 24h * 40);
    while (board->prune()) {
    }
    QCOMPARE(board.store().eventCount(), 0);
    board.reopen();
    QCOMPARE(levelOf(board, held), kOnHold);
    QCOMPARE(statusOf(board, held), Kind::SetAside);
    QCOMPARE(levelOf(board, ended), QString());
}

void AttentionTest::staysThroughNewRules()
{
    TestBoard board;
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon), s.ask(kNoon, u"May I?"_s)});
    set(board, s, kMuted);
    Rules rules;
    rules.stuck = 5min;
    board->setRules(rules, allOn());
    QCOMPARE(levelOf(board, s), kMuted);
    tickAt(board, kNoon + 5min);
    QCOMPARE(kindsIn(board), QStringList());
}

// After a step back to an older version, which leaves what it does not know.
void AttentionTest::keepsALevelOfANewerVersion()
{
    TestBoard board;
    board.startOver(ownTable());
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon)});
    set(board, s, u"trouble_only"_s);
    board->setSwitches(s.key(), {{u"pinned"_s, true}});
    board.setAttentionTable(AttentionTable::builtIn());
    board.reopen();
    QVERIFY(!sessionOf(board, s).attention && sessionOf(board, s).switches.isEmpty());
    board->apply({s.ask(kNoon, u"May I?"_s)});
    QVERIFY(dependsOnMe(sessionOf(board, s)));
    board.setAttentionTable(ownTable());
    board.reopen();
    QCOMPARE(levelOf(board, s), u"trouble_only"_s);
    QCOMPARE(sessionOf(board, s).switches, QStringList{u"pinned"_s});
}

void AttentionTest::isNotArchivedByTheClock()
{
    for (const QString &level : {kOnHold, kMuted}) {
        TestBoard board;
        Script idle(u"s1"_s), over(u"s2"_s), other(u"s3"_s);
        board->apply({idle.turn(kNoon), idle.turnEnd(kNoon), over.turn(kNoon), over.end(kNoon),
                      other.turn(kNoon), other.end(kNoon)});
        set(board, idle, level);
        set(board, over, level);
        tickAt(board, kNoon + 24h * 30);
        QVERIFY(!sessionOf(board, idle).archived && !sessionOf(board, over).archived);
        QVERIFY(sessionOf(board, other).archived);
        // The end of the level starts the clock again.
        set(board, over, kNormal);
        tickAt(board, kNoon + 24h * 30 + 59min);
        QVERIFY(!sessionOf(board, over).archived);
        tickAt(board, kNoon + 24h * 30 + 1h);
        QVERIFY(sessionOf(board, over).archived);
    }
}

void AttentionTest::isArchivedByHand()
{
    TestBoard board;
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon), s.turnEnd(kNoon)});
    set(board, s, kOnHold);
    board->setArchived(s.key(), true);
    QVERIFY(sessionOf(board, s).archived);
    QCOMPARE(levelOf(board, s), kOnHold);
    // Neither a level nor its end brings it back.
    set(board, s, kNormal);
    set(board, s, kMuted);
    QVERIFY(sessionOf(board, s).archived);
    board->setArchived(s.key(), false);
    QCOMPARE(levelOf(board, s), kMuted);
}

// One without a prompt leaves the board as it ends, but not while I keep it.
void AttentionTest::anEmptyOneStaysToo()
{
    TestBoard board;
    Script s(u"s1"_s);
    board->apply({s.start(kNoon)});
    set(board, s, kOnHold);
    board->apply({s.end(kNoon + 1min)});
    QVERIFY(!sessionOf(board, s).archived);
    QCOMPARE(board->sessions(false).size(), 1);
}

void AttentionTest::isNotStaleWhileItRests()
{
    TestBoard board;
    Script ready(u"s1"_s), asks(u"s2"_s), failed(u"s3"_s), works(u"s4"_s), other(u"s5"_s);
    board->apply({ready.turn(kNoon), ready.turnEnd(kNoon), asks.turn(kNoon),
                  asks.ask(kNoon, u"May I?"_s), failed.turn(kNoon),
                  failed.event(EventType::TurnError, kNoon), works.turn(kNoon), other.turn(kNoon),
                  other.turnEnd(kNoon)});
    for (const Script &s : {ready, asks, failed, works})
        set(board, s, kOnHold);
    tickAt(board, kNoon + 13h);
    for (const Script &s : {ready, asks, failed})
        QVERIFY2(!sessionOf(board, s).stale, qPrintable(s.key()));
    QVERIFY(sessionOf(board, works).stale); // it was at work, so it has crashed
    QVERIFY(sessionOf(board, other).stale);
    // At once, and not at the next tick.
    set(board, ready, kNormal);
    QVERIFY(sessionOf(board, ready).stale);
}

void AttentionTest::switchesAreSetByName()
{
    TestBoard board;
    board.startOver(ownTable());
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon)});
    const QSignalSpy changed(&*board, &Board::sessionsChanged);
    board->setSwitches(s.key(), {{u"plain"_s, true}});
    QCOMPARE(sessionOf(board, s).switches, QStringList{u"plain"_s});
    board->setSwitches(s.key(), {{u"pinned"_s, true}});
    QCOMPARE(sessionOf(board, s).switches, (QStringList{u"pinned"_s, u"plain"_s}));
    board->setSwitches(s.key(), {{u"pinned"_s, true}});
    board->setSwitches(s.key(), {});
    QCOMPARE(changed.count(), 2);
    // Beside any level, and through my prompts.
    set(board, s, kMuted);
    board->apply({s.turn(kNoon + 1min)});
    QCOMPARE(sessionOf(board, s).switches, (QStringList{u"pinned"_s, u"plain"_s}));
    board->setSwitches(s.key(), {{u"pinned"_s, false}});
    QCOMPARE(sessionOf(board, s).switches, QStringList{u"plain"_s});
}

void AttentionTest::aSwitchKeepsIt()
{
    TestBoard board;
    board.startOver(ownTable());
    Script pinned(u"s1"_s), plain(u"s2"_s);
    board->apply(
        {pinned.turn(kNoon), pinned.turnEnd(kNoon), plain.turn(kNoon), plain.turnEnd(kNoon)});
    board->setSwitches(pinned.key(), {{u"pinned"_s, true}});
    board->setSwitches(plain.key(), {{u"plain"_s, true}});
    tickAt(board, kNoon + 24h * 8);
    QVERIFY(!sessionOf(board, pinned).archived && !sessionOf(board, pinned).stale);
    QVERIFY(sessionOf(board, plain).archived);
    QVERIFY(board->isKept(pinned.key()) && !board->isKept(plain.key()));
    QVERIFY(!board->isKept(u"claude:none"_s));
}

// Its question went stale before anybody was told, as while the collector was off.
void AttentionTest::aSwitchBringsUpNothingOld()
{
    TestBoard board;
    board.startOver(ownTable());
    Script s(u"s1"_s);
    board->apply({s.turn(kNoon), s.ask(kNoon, u"May I?"_s)});
    board.setTime(kNoon + 13h);
    board->setSwitches(s.key(), {{u"pinned"_s, true}});
    QVERIFY(!sessionOf(board, s).stale && dependsOnMe(sessionOf(board, s)));
    tickAt(board, kNoon + 13h + 1min);
    QCOMPARE(kindsIn(board), QStringList());
}

// Beside a session like it that is none: the same status and the same count at every step, until
// the clocks archive the other one.
void AttentionTest::aFavoriteIsOnlyKept()
{
    TestBoard board;
    Script s(u"s1"_s), other(u"s2"_s);
    board->apply({s.turn(kNoon), other.turn(kNoon)});
    board->setSwitches(s.key(), {{kFavorite, true}});
    const auto areAlike = [&] {
        const Session mine = sessionOf(board, s);
        const Session plain = sessionOf(board, other);
        return !mine.attention && mine.status == plain.status && mine.state == plain.state &&
               dependsOnMe(mine) == dependsOnMe(plain) && mine.unseenSince == plain.unseenSince;
    };
    QVERIFY(areAlike());
    board->apply({s.ask(kNoon + 1min, u"May I?"_s), other.ask(kNoon + 1min, u"May I?"_s)});
    tickAt(board, kNoon + 2min);
    QVERIFY(areAlike() && dependsOnMe(sessionOf(board, s)));
    QCOMPARE(kindsIn(board).size(), 2);
    // My prompt does not end it, and neither does a restart.
    board->apply({s.turn(kNoon + 3min), other.turn(kNoon + 3min), s.turnEnd(kNoon + 4min),
                  other.turnEnd(kNoon + 4min)});
    board.reopen();
    tickAt(board, kNoon + 5min);
    QVERIFY(areAlike());
    QCOMPARE(sessionOf(board, s).switches, QStringList{kFavorite});

    tickAt(board, kNoon + 24h * 8);
    QVERIFY(!sessionOf(board, s).archived && sessionOf(board, other).archived);
    // I can, and it is a favorite in the archive too.
    board->setArchived(s.key(), true);
    QVERIFY(sessionOf(board, s).archived);
    QCOMPARE(sessionOf(board, s).switches, QStringList{kFavorite});
    board->setArchived(s.key(), false);
    board->setSwitches(s.key(), {{kFavorite, false}});
    tickAt(board, kNoon + 24h * 16);
    QVERIFY(sessionOf(board, s).archived);
}

QTEST_GUILESS_MAIN(AttentionTest)
#include "tst_attention.moc"
