// Which sessions have the bell of a notification: for how long, and what takes it away.
#include "protocol/Session.h"
#include "ui/data/NoticeMarks.h"

#include <QTest>

using namespace highraven;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

const Time kNow{std::chrono::sys_days(std::chrono::year(2026) / 12 / 25) + 12h};
const QString kOne = u"claude:1"_s;

Notice notice(qint64 id, const QString &kind, Time time = kNow, const QString &session = kOne)
{
    Notice notice;
    notice.id = id;
    notice.kind = kind;
    notice.time = time;
    notice.sessionId = session;
    return notice;
}

Session session(SessionState state, std::optional<WorkStatus::Kind> work = std::nullopt)
{
    Session session;
    session.id = kOne;
    session.state = state;
    if (work)
        session.work.emplace().kind = *work;
    return session;
}

// The ID of the notice that shows, or 0.
qint64 shown(const NoticeMarks &marks, Time now = kNow, const QString &session = kOne)
{
    const Notice *notice = marks.of(session, now);
    return notice ? notice->id : 0;
}

} // namespace

class NoticeMarksTest : public QObject
{
    Q_OBJECT

private slots:
    void onlyForAWhile()
    {
        NoticeMarks marks;
        QVERIFY(marks.add(notice(1, u"needs_input"_s), kNow));
        QCOMPARE(shown(marks), 1);
        QCOMPARE(shown(marks, kNow, u"claude:2"_s), 0);
        QCOMPARE(shown(marks, kNow + NoticeMarks::kShown - 1ms), 1);
        QCOMPARE(shown(marks, kNow + NoticeMarks::kShown), 0);
        // One that is told of late, and one of no session.
        QVERIFY(!marks.add(notice(2, u"error"_s, kNow - NoticeMarks::kShown), kNow));
        QVERIFY(!marks.add(notice(3, u"error"_s, kNow, {}), kNow));
        QCOMPARE(shown(marks), 1);
    }

    void anAnswer()
    {
        NoticeMarks marks;
        marks.add(notice(1, u"needs_input"_s), kNow);
        const Session asks = session(SessionState::NeedsInput);
        QVERIFY(!marks.look(kOne, &asks, 1));
        QCOMPARE(shown(marks), 1);
        const Session works = session(SessionState::Working);
        QVERIFY(!marks.look(u"claude:2"_s, &works, 1));
        QVERIFY(marks.look(kOne, &works, 1));
        QCOMPARE(shown(marks), 0);
        // The collector tells again of it when all is loaded again, and the session asks anew.
        QVERIFY(!marks.add(notice(1, u"needs_input"_s), kNow));
        QVERIFY(marks.add(notice(2, u"needs_input"_s), kNow));
        QCOMPARE(shown(marks), 2);
    }

    // The session is from before the notice.
    void oneThatTheSessionIsTooOldFor()
    {
        NoticeMarks marks;
        marks.add(notice(2, u"needs_input"_s), kNow);
        const Session works = session(SessionState::Working);
        QVERIFY(!marks.look(kOne, &works, 1));
        QVERIFY(!marks.look(kOne, nullptr, 1));
        QCOMPARE(shown(marks), 2);
        QVERIFY(marks.look(kOne, &works, 2));
        QCOMPARE(shown(marks), 0);
    }

    void whatOnlyHappenedStays()
    {
        NoticeMarks marks;
        marks.add(notice(1, u"turn_finished"_s), kNow);
        const Session works = session(SessionState::Working);
        QVERIFY(!marks.look(kOne, &works, 1));
        QCOMPARE(shown(marks), 1);
        QVERIFY(marks.look(kOne, nullptr, 1)); // hidden, or gone
        QCOMPARE(shown(marks), 0);
    }

    void dismissed()
    {
        NoticeMarks marks;
        marks.add(notice(1, u"needs_input"_s), kNow);
        QVERIFY(!marks.remove({7}));
        QVERIFY(marks.remove({1, 7}));
        QCOMPARE(shown(marks), 0);
        // An answer from before that comes after it.
        QVERIFY(!marks.add(notice(1, u"needs_input"_s), kNow));
        QVERIFY(!marks.add(notice(7, u"needs_input"_s), kNow));
        QCOMPARE(shown(marks), 0);
    }

    // The second question takes the place of the first one, which does not come back.
    void severalOfOneSession()
    {
        NoticeMarks marks;
        marks.add(notice(1, u"pr_blocked"_s), kNow);
        marks.add(notice(2, u"may_need_input"_s), kNow);
        QVERIFY(marks.add(notice(4, u"needs_input"_s), kNow));
        QVERIFY(!marks.add(notice(2, u"may_need_input"_s), kNow));
        QCOMPARE(shown(marks), 4);
        QVERIFY(marks.remove({4}));
        QCOMPARE(shown(marks), 1); // the other matter goes on
        QCOMPARE(marks.sessions(), QSet<QString>{kOne});
    }

    // Checks that no status tells of say nothing of when they are over.
    void failedChecks()
    {
        using Kind = WorkStatus::Kind;
        NoticeMarks marks;
        marks.add(notice(1, u"ci_failed"_s), kNow);
        const Session fine = session(SessionState::Finished, Kind::ReadyToMerge);
        const Session blocked = session(SessionState::Finished, Kind::PullBlocked);
        QVERIFY(!marks.look(kOne, &fine, 1));
        QVERIFY(!marks.look(kOne, &blocked, 1));
        QCOMPARE(shown(marks), 1);
        QVERIFY(marks.look(kOne, &fine, 1));
        QCOMPARE(shown(marks), 0);
    }
};

QTEST_GUILESS_MAIN(NoticeMarksTest)
#include "tst_noticemarks.moc"
