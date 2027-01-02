#include "TestBoard.h"
#include "protocol/Json.h"
#include "protocol/Text.h"

#include <QSignalSpy>
#include <QTest>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{

using Kind = SessionMark::Kind;

const QString kLaptop = u"laptop"_s;

Event titled(Event event, const QString &title)
{
    event.title = title;
    event.titleSource = TitleSource::Custom;
    return event;
}

SessionMark mark(const Script &script, const QString &title, Time at)
{
    SessionMark made{script.key(), Kind::Title, false, std::nullopt, at};
    made.title = title;
    return made;
}

// As they arrive on the other side.
QList<SessionMark> sent(const QList<SessionMark> &marks)
{
    QList<SessionMark> read;
    for (const SessionMark &one : marks) {
        QString error;
        read += SessionMark::fromJson(one.toJson(), &error);
        if (!error.isEmpty())
            qFatal("%s", qPrintable(error));
    }
    return read;
}

} // namespace

// The titles that I give sessions (docs/protocol.md, "My own titles").
class TitlesTest : public QObject
{
    Q_OBJECT

private slots:
    void mineInPlaceOfTheAgents();
    void theAgentsOwnTypedAgain();
    void refusesWhatIsNoTitle();
    void staysAfterARestart();
    void wherever();
    void betweenTwoCollectors();
    void theLaterOneCounts();
    void aTitleWhileItIsSent();
    void readsOnlyTitles_data();
    void readsOnlyTitles();
};

void TitlesTest::mineInPlaceOfTheAgents()
{
    TestBoard board;
    Script s(u"s1"_s);
    board->apply({titled(s.start(kNoon), u"Fix the cart"_s)});
    QVERIFY(!board->session(s.key()).isRenamed);
    const QSignalSpy changed(&*board, &Board::sessionsChanged);

    board->setTitle(s.key(), u"  The\n cart "_s);
    Session session = board->session(s.key());
    QCOMPARE(session.title, u"The cart"_s);
    QVERIFY(session.isRenamed);
    QCOMPARE(session.originalTitle, u"Fix the cart"_s);
    QCOMPARE(changed.count(), 1);
    board->setTitle(s.key(), u"The cart"_s); // nothing new
    QCOMPARE(changed.count(), 1);

    // The agent goes on with its own, which shows again when I restore it.
    board->apply({titled(s.turn(kNoon + 1min), u"Fix the cart and the till"_s)});
    session = board->session(s.key());
    QCOMPARE(session.title, u"The cart"_s);
    QCOMPARE(session.originalTitle, u"Fix the cart and the till"_s);
    board->restoreTitle(s.key());
    session = board->session(s.key());
    QCOMPARE(session.title, u"Fix the cart and the till"_s);
    QVERIFY(!session.isRenamed);
    QCOMPARE(session.originalTitle, QString());
}

void TitlesTest::theAgentsOwnTypedAgain()
{
    TestBoard board;
    Script s(u"s1"_s);
    board->apply({titled(s.start(kNoon), u"Fix the cart"_s)});
    board->setTitle(s.key(), u"Fix the cart"_s);
    QVERIFY(!board->session(s.key()).isRenamed);
    QVERIFY(board->pendingMarks(kLaptop).isEmpty());
    board->setTitle(s.key(), u"The cart"_s);
    board->setTitle(s.key(), u"Fix the cart"_s);
    QVERIFY(!board->session(s.key()).isRenamed);
}

void TitlesTest::refusesWhatIsNoTitle()
{
    TestBoard board;
    Script s(u"s1"_s);
    board->apply({s.start(kNoon)});
    QVERIFY_THROWS_EXCEPTION(RequestError, board->setTitle(s.key(), u" \n"_s));
    QVERIFY_THROWS_EXCEPTION(RequestError, board->setTitle(s.key(), QString(kMaxTitle + 1, u'x')));
    QVERIFY_THROWS_EXCEPTION(RequestError, board->setTitle(u"claude:none"_s, u"x"_s));
    QVERIFY(!board->session(s.key()).isRenamed);
    board->setTitle(s.key(), QString(kMaxTitle, u'x'));
    QCOMPARE(board->session(s.key()).title, QString(kMaxTitle, u'x'));
    QCOMPARE(board->session(s.key()).originalTitle, QString()); // it had none
}

void TitlesTest::staysAfterARestart()
{
    TestBoard board;
    Script s(u"s1"_s);
    board.setTime(kNoon + 1min);
    board->apply({titled(s.start(kNoon), u"Fix the cart"_s)});
    board->setTitle(s.key(), u"The cart"_s);
    board.reopen();
    QCOMPARE(board->session(s.key()).title, u"The cart"_s);
    QCOMPARE(board->session(s.key()).originalTitle, u"Fix the cart"_s);
    QCOMPARE(board->pendingMarks(kLaptop), (QList{mark(s, u"The cart"_s, kNoon + 1min)}));
    board->restoreTitle(s.key());
    board.reopen();
    QVERIFY(!board->session(s.key()).isRenamed);
}

// Also in the activity and the notices, which have a title of their own.
void TitlesTest::wherever()
{
    TestBoard board;
    Script s(u"s1"_s);
    board->apply({titled(s.turn(kNoon), u"Fix the cart"_s)});
    board->setTitle(s.key(), u"The cart"_s);
    board.setTime(kNoon + 1min);
    board->apply({s.ask(kNoon + 1min, u"May I?"_s)});
    const ActivityPage page = board->activity({}, 10);
    QVERIFY(!page.entries.isEmpty());
    for (const Activity &entry : page.entries)
        QCOMPARE(entry.title, u"The cart"_s);
    board.setTime(kNoon + 10min);
    board->tick();
    const QList<Notice> notices = board->noticesAfter(0);
    QCOMPARE(notices.size(), 1);
    QCOMPARE(notices.first().title, u"The cart"_s);
}

void TitlesTest::betweenTwoCollectors()
{
    TestBoard primary, secondary;
    Script s(u"s1"_s);
    for (TestBoard *board : {&primary, &secondary}) {
        board->setTime(kNoon + 1min);
        (*board)->apply({titled(s.start(kNoon), u"Fix the cart"_s)});
    }
    // From the secondary.
    secondary->setTitle(s.key(), u"The cart"_s);
    const QSignalSpy changed(&*primary, &Board::sessionsChanged);
    const QSignalSpy activity(&*primary, &Board::activityChanged);
    QList<SessionMark> pending = secondary->pendingMarks(kLaptop);
    QCOMPARE(pending, (QList{mark(s, u"The cart"_s, kNoon + 1min)}));
    secondary->acknowledgeMarks(pending, primary->takeSecondaryMarks(sent(pending), kLaptop));
    QVERIFY(secondary->pendingMarks(kLaptop).isEmpty());
    QCOMPARE(primary->session(s.key()).title, u"The cart"_s);
    QCOMPARE(changed.count(), 1);
    QCOMPARE(activity.count(), 1);

    // And back from the primary, where I restore it.
    primary.setTime(kNoon + 2min);
    primary->restoreTitle(s.key());
    const Board::MarksPage page = primary->marksAfter(secondary->marksFetched(), kLaptop);
    QCOMPARE(page.marks, (QList{mark(s, {}, kNoon + 2min)}));
    secondary->takePrimaryMarks(sent(page.marks), page.newest, kLaptop);
    QVERIFY(!secondary->session(s.key()).isRenamed);
    QVERIFY(secondary->pendingMarks(kLaptop).isEmpty());
}

void TitlesTest::theLaterOneCounts()
{
    TestBoard primary;
    Script s(u"s1"_s);
    primary->apply({titled(s.start(kNoon), u"Fix the cart"_s)});
    primary.setTime(kNoon + 10min);
    primary->setTitle(s.key(), u"Mine"_s);
    const qint64 newest = primary->marksAfter(0, kLaptop).newest;
    primary->takeSecondaryMarks({mark(s, u"Older"_s, kNoon + 5min)}, kLaptop);
    QCOMPARE(primary->session(s.key()).title, u"Mine"_s);
    // Its own goes to the secondary again.
    QCOMPARE(primary->marksAfter(newest, kLaptop).marks,
             (QList{mark(s, u"Mine"_s, kNoon + 10min)}));
    primary->takeSecondaryMarks({mark(s, u"Later"_s, kNoon + 11min)}, kLaptop);
    QCOMPARE(primary->session(s.key()).title, u"Later"_s);
    primary->takeSecondaryMarks({mark(s, {}, kNoon + 12min)}, kLaptop);
    QCOMPARE(primary->session(s.key()).title, u"Fix the cart"_s);
}

void TitlesTest::aTitleWhileItIsSent()
{
    TestBoard secondary;
    Script s(u"s1"_s);
    secondary->apply({s.start(kNoon)});
    secondary.setTime(kNoon + 1min);
    secondary->setTitle(s.key(), u"One"_s);
    const QList<SessionMark> first = secondary->pendingMarks(kLaptop);
    secondary.setTime(kNoon + 2min);
    secondary->setTitle(s.key(), u"Two"_s);
    secondary->acknowledgeMarks(first, {});
    QCOMPARE(secondary->pendingMarks(kLaptop), (QList{mark(s, u"Two"_s, kNoon + 2min)}));
}

void TitlesTest::readsOnlyTitles_data()
{
    QTest::addColumn<QJsonValue>("title");
    QTest::newRow("empty") << QJsonValue(QString());
    QTest::newRow("spaces") << QJsonValue(u"  "_s);
    QTest::newRow("a number") << QJsonValue(5);
}

void TitlesTest::readsOnlyTitles()
{
    QFETCH(const QJsonValue, title);
    QJsonObject json = mark(Script(u"s1"_s), u"One"_s, kNoon).toJson();
    QString error;
    QCOMPARE(SessionMark::fromJson(json, &error).size(), 1);
    json.insert("title"_L1, title);
    QVERIFY(SessionMark::fromJson(json, &error).isEmpty());
    QVERIFY(!error.isEmpty());
}

QTEST_GUILESS_MAIN(TitlesTest)
#include "tst_titles.moc"
