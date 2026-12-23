// Reading the reply to /highraven-progress.
#include "watcher/ProgressText.h"

#include <QTest>

using namespace highraven;
using namespace Qt::StringLiterals;

class ProgressTextTest : public QObject
{
    Q_OBJECT

private slots:
    void readsAll()
    {
        const auto progress = progressIn(u"Progress: 65%\n"
                                         "Steps: 13/20\n"
                                         "Goal: Move the settings pages\n"
                                         "Now: Accounts page\n"
                                         "Next: Notifications page\n"
                                         "- [x] General page (2)\n"
                                         "- [~] Accounts page (3)\n"
                                         "- [ ] Notifications page\n"_s);
        QVERIFY(progress);
        QCOMPARE(progress->percent.value_or(-1), 65);
        QVERIFY(!progress->isGuess);
        QCOMPARE(progress->done, 13);
        QCOMPARE(progress->total, 20);
        QCOMPARE(progress->goal, u"Move the settings pages"_s);
        QCOMPARE(progress->now, u"Accounts page"_s);
        QCOMPARE(progress->next, u"Notifications page"_s);
        const QList<Task> steps{{u"General page"_s, Task::Status::Completed, {}},
                                {u"Accounts page"_s, Task::Status::InProgress, {}},
                                {u"Notifications page"_s, Task::Status::Pending, {}}};
        QCOMPARE(progress->steps, steps);
    }

    void worksOutThePercentage_data()
    {
        QTest::addColumn<QString>("reply");
        QTest::addColumn<int>("percent"); // -1 for no report
        QTest::addColumn<bool>("isGuess");
        QTest::addColumn<QString>("count");
        QTest::newRow("its guess") << u"Progress: 60%"_s << 60 << true << u"0/0"_s;
        QTest::newRow("as it may write it")
            << u"Sure!\n\n**progress:** ~60.5 % or so"_s << 60 << true << u"0/0"_s;
        QTest::newRow("too much") << u"Progress: 250%"_s << 100 << true << u"0/0"_s;
        QTest::newRow("the count goes first")
            << u"Progress: 90%\nSteps: 1 of 3"_s << 33 << false << u"1/3"_s;
        QTest::newRow("a count alone") << u"Steps: 20/20"_s << 100 << false << u"20/20"_s;
        QTest::newRow("a count that cannot be")
            << u"Progress: 40%\nSteps: 5/3"_s << 40 << true << u"0/0"_s;
        QTest::newRow("a count of nothing")
            << u"Progress: 40%\nSteps: 0/0"_s << 40 << true << u"0/0"_s;
        // 2 of 2, and half of 3, of 6.
        QTest::newRow("the list by its sizes")
            << u"Progress: 90%\n- [X] a (2)\n* [~] b (3)\n[ ] c"_s << 58 << false << u"1/3"_s;
        QTest::newRow("a list without sizes")
            << u"- [x] a\n- [ ] b (4)"_s << 50 << false << u"1/2"_s;
        QTest::newRow("in a block") << u"```\nProgress: 5%\n```"_s << 5 << true << u"0/0"_s;
        QTest::newRow("words") << u"Progress: good"_s << -1 << false << QString();
        QTest::newRow("only in a sentence")
            << u"The progress: 60% is done"_s << -1 << false << QString();
        QTest::newRow("nothing") << QString() << -1 << false << QString();
    }
    void worksOutThePercentage()
    {
        QFETCH(QString, reply);
        QFETCH(int, percent);
        QFETCH(bool, isGuess);
        QFETCH(QString, count);
        const auto progress = progressIn(reply);
        QCOMPARE(progress.has_value(), percent >= 0);
        if (!progress)
            return;
        QCOMPARE(progress->percent.value_or(-1), percent);
        QCOMPARE(progress->isGuess, isGuess);
        QCOMPARE(u"%1/%2"_s.arg(progress->done).arg(progress->total), count);
    }

    // It sends only what it has at hand.
    void needsNoPercentage()
    {
        const auto progress = progressIn(u"Goal: Ship the cart\nNow: Tests"_s);
        QVERIFY(progress);
        QVERIFY(!progress->percent);
        QVERIFY(!progress->isGuess);
        QCOMPARE(progress->total, 0);
        QCOMPARE(progress->current(), u"Tests"_s);
    }

    void keepsWhatIsPrivate()
    {
        const auto progress = progressIn(u"Progress: 10%\nNow: edit /Users/me/shop/cart.cpp\n"
                                         "- [ ] read /Users/me/shop/notes.txt"_s);
        QVERIFY(progress);
        QVERIFY2(!progress->now.contains(u"/Users"_s), qPrintable(progress->now));
        QVERIFY2(!progress->steps[0].text.contains(u"/Users"_s),
                 qPrintable(progress->steps[0].text));
    }

    void hasLimits()
    {
        QString reply = u"Progress: 10%\nGoal: "_s + QString(5000, u'a') + u'\n';
        for (int i = 0; i < 100; ++i)
            reply += u"- [x] step\n"_s;
        const auto progress = progressIn(reply);
        QVERIFY(progress);
        QCOMPARE(progress->steps.size(), kMaxTasks);
        QCOMPARE(progress->total, int(kMaxTasks));
        QCOMPARE(progress->goal.size(), kMaxTask);
    }
};

QTEST_GUILESS_MAIN(ProgressTextTest)
#include "tst_progresstext.moc"
