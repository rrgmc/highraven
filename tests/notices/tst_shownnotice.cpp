// When the matter of a notification is settled. The phones have the same rule, and the same tests:
// SettledTest.kt and SettledTests.swift.
#include "notices/ShownNotice.h"
#include "protocol/Session.h"

#include <QTest>

using namespace highraven;
using namespace Qt::StringLiterals;

namespace
{

using Kind = WorkStatus::Kind;

Session session(SessionState state, std::optional<Kind> work = std::nullopt)
{
    Session session;
    session.id = u"claude:1"_s;
    session.state = state;
    session.status = statusOf(session);
    if (work)
        session.work.emplace().kind = *work;
    return session;
}

ShownNotice notice(const QString &kind, const QString &id = u"claude:1"_s)
{
    return {.name = u"e1"_s, .id = 7, .collector = u"home"_s, .sessionId = id, .kind = kind};
}

bool isSettled(const QString &kind, const Session &session)
{
    return notice(kind).isSettled(&session);
}

} // namespace

class ShownNoticeTest : public QObject
{
    Q_OBJECT

private slots:
    void aSessionThatIsArchivedOrGone()
    {
        for (const QString &kind : {u"needs_input"_s, u"all_merged"_s, u"from_the_future"_s})
            QVERIFY2(notice(kind).isSettled(nullptr), qPrintable(kind));
    }

    void anAnswerSettlesAQuestion()
    {
        for (const QString &kind : {u"needs_input"_s, u"may_need_input"_s}) {
            QVERIFY(!isSettled(kind, session(SessionState::NeedsInput)));
            // It asked, and goes on without the answer for now.
            Session meanwhile = session(SessionState::Background);
            meanwhile.needs.emplace();
            QVERIFY(!isSettled(kind, meanwhile));
            Session reports = session(SessionState::Working);
            reports.stillAsks = true;
            QVERIFY(!isSettled(kind, reports));
            QVERIFY(isSettled(kind, session(SessionState::Working)));
            QVERIFY(isSettled(kind, session(SessionState::Ended)));
        }
    }

    void errorsAndStuckOnes()
    {
        QVERIFY(!isSettled(u"error"_s, session(SessionState::Error)));
        QVERIFY(isSettled(u"error"_s, session(SessionState::Working)));
        Session stuck = session(SessionState::Working);
        QVERIFY(isSettled(u"stuck"_s, stuck));
        stuck.stuck = true;
        QVERIFY(!isSettled(u"stuck"_s, stuck));
    }

    void aPullRequest_data()
    {
        QTest::addColumn<Kind>("work");
        QTest::newRow("ci_failed") << Kind::PullBlocked;
        QTest::newRow("pr_blocked") << Kind::PullBlocked;
        QTest::newRow("ready_to_merge") << Kind::ReadyToMerge;
        QTest::newRow("not_landed") << Kind::NotLanded;
    }

    void aPullRequest()
    {
        const QString kind = QString::fromLatin1(QTest::currentDataTag());
        QFETCH(const Kind, work);
        QVERIFY(!isSettled(kind, session(SessionState::Finished, work)));
        // Still there beside the work, or behind a question.
        QVERIFY(!isSettled(kind, session(SessionState::Working, work)));
        QVERIFY(!isSettled(kind, session(SessionState::NeedsInput)));
        QVERIFY(!isSettled(kind, session(SessionState::Unknown)));
        QVERIFY(isSettled(kind, session(SessionState::Finished, Kind::Merged)));
        QVERIFY(isSettled(kind, session(SessionState::Finished)));
        QVERIFY(isSettled(kind, session(SessionState::Working)));
    }

    // I put off what it waits for, so its notice goes. One of a pull request has nothing to do
    // with that.
    void settingAsideSettlesTheWait()
    {
        const auto aside = [](SessionState state) {
            Session put = session(state);
            put.status.kind = SessionStatus::Kind::SetAside;
            return put;
        };
        QVERIFY(isSettled(u"needs_input"_s, aside(SessionState::NeedsInput)));
        QVERIFY(isSettled(u"may_need_input"_s, aside(SessionState::NeedsInput)));
        QVERIFY(isSettled(u"error"_s, aside(SessionState::Error)));
        Session stuck = aside(SessionState::Working);
        stuck.stuck = true;
        QVERIFY(isSettled(u"stuck"_s, stuck));
        for (const QString &kind : {u"pr_blocked"_s, u"ready_to_merge"_s, u"pr_merged"_s})
            QVERIFY2(!isSettled(kind, aside(SessionState::NeedsInput)), qPrintable(kind));
    }

    void whatOnlyHappenedStays()
    {
        for (const QString &kind : {u"pr_merged"_s, u"all_merged"_s, u"tag_passed"_s, u"pushed"_s,
                                    u"turn_finished"_s, u"from_the_future"_s})
            QVERIFY2(!isSettled(kind, session(SessionState::Ended)), qPrintable(kind));
        // Also when the session goes on by itself: it says so only once.
        QVERIFY(!isSettled(u"turn_finished"_s, session(SessionState::Working)));
    }

    void theSameMatter()
    {
        const ShownNotice question = notice(u"needs_input"_s);
        QVERIFY(question.isAboutSameAs(question));
        QVERIFY(question.isAboutSameAs(notice(u"may_need_input"_s))); // a guess
        QVERIFY(!question.isAboutSameAs(notice(u"error"_s)));
        QVERIFY(!question.isAboutSameAs(notice(u"needs_input"_s, u"claude:2"_s)));
        QVERIFY(!notice(u"error"_s, {}).isAboutSameAs(notice(u"error"_s, {})));
    }

    void isKept()
    {
        ShownNotice one = notice(u"ci_failed"_s);
        one.wasTrue = true;
        QCOMPARE(ShownNotice::fromJson(one.toJson()), one);
    }
};

QTEST_GUILESS_MAIN(ShownNoticeTest)
#include "tst_shownnotice.moc"
