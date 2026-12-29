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
        QVERIFY(progress->isGuess);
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
        QTest::newRow("in words") << u"Progress: 60 percent."_s << 60 << true << u"0/0"_s;
        QTest::newRow("no share") << u"Progress: 3 pages"_s << -1 << false << QString();
        QTest::newRow("too much") << u"Progress: 250%"_s << 100 << true << u"0/0"_s;
        QTest::newRow("its guess goes before the count")
            << u"Progress: 90%\nSteps: 1 of 3"_s << 90 << true << u"1/3"_s;
        QTest::newRow("its guess goes before the list")
            << u"Progress: 77%\nSteps: 1/2\n- [x] a (1)\n- [~] b (3)"_s << 77 << true << u"1/2"_s;
        QTest::newRow("a count alone") << u"Steps: 20/20"_s << 100 << false << u"20/20"_s;
        QTest::newRow("a count that cannot be")
            << u"Progress: 40%\nSteps: 5/3"_s << 40 << true << u"0/0"_s;
        QTest::newRow("a count of nothing")
            << u"Progress: 40%\nSteps: 0/0"_s << 40 << true << u"0/0"_s;
        // 2 of 2, and half of 3, of 6.
        QTest::newRow("the list by its sizes")
            << u"- [X] a (2)\n* [~] b (3)\n[ ] c"_s << 58 << false << u"1/3"_s;
        QTest::newRow("the list goes before the count")
            << u"Steps: 1/3\n- [x] a (2)\n- [~] b (3)\n- [ ] c"_s << 58 << false << u"1/3"_s;
        QTest::newRow("a list of only some steps")
            << u"Steps: 3/4\n- [~] c\n- [ ] d"_s << 75 << false << u"3/4"_s;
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

    void readsTimes_data()
    {
        QTest::addColumn<QString>("said");
        QTest::addColumn<int>("seconds"); // 0 for one that is left out
        constexpr int minute = 60;
        constexpr int hour = 60 * minute;
        QTest::newRow("minutes") << u"45m"_s << 45 * minute;
        QTest::newRow("in words") << u"about 45 minutes, or so"_s << 45 * minute;
        QTest::newRow("a guess") << u"~2 hrs"_s << 2 * hour;
        QTest::newRow("bold") << u"**1H 30M**"_s << 90 * minute;
        QTest::newRow("together") << u"1h30m"_s << 90 * minute;
        QTest::newRow("a part of an hour") << u"1.5h"_s << 90 * minute;
        QTest::newRow("a day") << u"1 day 2h"_s << 26 * hour;
        QTest::newRow("a range") << u"30-60m"_s << 45 * minute;
        QTest::newRow("a range in words") << u"30 to 60 min"_s << 45 * minute;
        QTest::newRow("a range of two units") << u"30m – 1h 30m"_s << 60 * minute;
        QTest::newRow("a range of hours") << u"1-2h"_s << 90 * minute;
        QTest::newRow("more behind it") << u"20 min to go (2 of 3 tests)"_s << 20 * minute;
        QTest::newRow("the longest") << u"7d"_s << kMaxReportSeconds;
        QTest::newRow("too long") << u"8d"_s << 0;
        QTest::newRow("no unit") << u"45"_s << 0;
        QTest::newRow("half a unit") << u"1h30"_s << 0;
        QTest::newRow("a time of day") << u"14:30"_s << 0;
        QTest::newRow("another unit") << u"3 months"_s << 0;
        QTest::newRow("a count") << u"5 more tests"_s << 0;
        QTest::newRow("a range that goes down") << u"2h-30m"_s << 0;
        QTest::newRow("nothing left") << u"0m"_s << 0;
        QTest::newRow("words") << u"unknown"_s << 0;
    }
    void readsTimes()
    {
        QFETCH(QString, said);
        QFETCH(int, seconds);
        const auto progress = progressIn(u"Progress: 10%\nETA: "_s + said + u"\nEvery: "_s + said +
                                         u"\nNow: Tests"_s);
        QVERIFY(progress);
        QCOMPARE(progress->etaSeconds, seconds);
        QCOMPARE(progress->everySeconds, seconds);
        QCOMPARE(progress->now, u"Tests"_s); // and it spoils nothing else
        // An interval alone says nothing of the work.
        QCOMPARE(progressIn(u"ETA: "_s + said).has_value(), seconds > 0);
        QVERIFY(!progressIn(u"Every: "_s + said));
    }

    void readsOneLine_data()
    {
        QTest::addColumn<QString>("reply");
        QTest::addColumn<int>("percent"); // -1 for none
        QTest::addColumn<QString>("count");
        QTest::addColumn<int>("eta");
        QTest::addColumn<int>("every");
        QTest::addColumn<QString>("now");
        const int minute = 60;
        QTest::newRow("all") << u"65% · 13/20 · 45m left · every 10m · Accounts page"_s
                             << 65 << u"13/20"_s << 45 * minute << 10 * minute
                             << u"Accounts page"_s;
        QTest::newRow("no time left")
            << u"50% · 3/6 · every 10m · waiting for CI"_s << 50 << u"3/6"_s << 0 << 10 * minute
            << u"waiting for CI"_s;
        QTest::newRow("as it may write it")
            << u"Here it is:\n\n**~65%** · `13 / 20` · about 1h 30m left | Accounts page"_s << 65
            << u"13/20"_s << 90 * minute << 0 << u"Accounts page"_s;
        QTest::newRow("only the percentage") << u"65%"_s << 65 << u"0/0"_s << 0 << 0 << QString();
        QTest::newRow("no percentage")
            << u"13/20 · Accounts page"_s << 65 << u"13/20"_s << 0 << 0 << u"Accounts page"_s;
        QTest::newRow("only the time")
            << u"45m · Tests"_s << -1 << u"0/0"_s << 45 * minute << 0 << u"Tests"_s;
        QTest::newRow("work with a number in it")
            << u"65% · 2h timeouts · 5 of 6 pages"_s << 65 << u"0/0"_s << 0 << 0
            << u"2h timeouts · 5 of 6 pages"_s;
        QTest::newRow("the count of a test run")
            << u"65% · 45m left · desktop tests 120/250, then iOS"_s << 65 << u"0/0"_s
            << 45 * minute << 0 << u"desktop tests 120/250, then iOS"_s;
        QTest::newRow("a count that cannot be")
            << u"65% · 9/4 · Tests"_s << 65 << u"0/0"_s << 0 << 0 << u"Tests"_s;
        QTest::newRow("in a block")
            << u"```\n65% · Tests\n```"_s << 65 << u"0/0"_s << 0 << 0 << u"Tests"_s;
    }
    void readsOneLine()
    {
        QFETCH(QString, reply);
        QFETCH(QString, count);
        const auto progress = progressIn(reply);
        QVERIFY(progress);
        QTEST(progress->percent.value_or(-1), "percent");
        QCOMPARE(u"%1/%2"_s.arg(progress->done).arg(progress->total), count);
        QTEST(progress->etaSeconds, "eta");
        QTEST(progress->everySeconds, "every");
        QTEST(progress->now, "now");
    }

    // The time is then only of the work that follows.
    void readsWhatItWaitsFor_data()
    {
        QTest::addColumn<QString>("reply");
        QTest::addColumn<int>("eta");
        QTest::addColumn<QString>("after");
        QTest::addColumn<QString>("now");
        QTest::newRow("in one line") << u"15% · 45m left after !123 merges · every 10m · Tests"_s
                                     << 45 * 60 << u"!123 merges"_s << u"Tests"_s;
        QTest::newRow("in other words") << u"15% · ~1h left, once #7 is reviewed · Tests"_s
                                        << 60 * 60 << u"#7 is reviewed"_s << u"Tests"_s;
        QTest::newRow("in lines") << u"ETA: 45m after the review\nNow: Tests"_s << 45 * 60
                                  << u"the review"_s << u"Tests"_s;
        QTest::newRow("none") << u"15% · 45m left · Tests"_s << 45 * 60 << QString() << u"Tests"_s;
        QTest::newRow("nothing named")
            << u"15% · 45m left after · Tests"_s << 0 << QString() << u"45m left after · Tests"_s;
        QTest::newRow("a part of the work")
            << u"15% · 2h after midnight"_s << 0 << QString() << u"2h after midnight"_s;
    }
    void readsWhatItWaitsFor()
    {
        QFETCH(QString, reply);
        const auto progress = progressIn(reply);
        QVERIFY(progress);
        QTEST(progress->etaSeconds, "eta");
        QTEST(progress->after, "after");
        QTEST(progress->now, "now");
    }

    void noReportInWords()
    {
        for (const char *reply : {"The tests pass · all is well", "Every page is done.",
                                  "It took 45 minutes · Tests", "every 10m"})
            QVERIFY2(!progressIn(QString::fromUtf8(reply)), reply);
    }

    void readsMilestones()
    {
        const QString text = u"The pages work.\n\nHigh Raven: 40% · 8/20\nNow the tests.\n"
                             "**High Raven:** 65% · 13/20 · 45m left · Accounts page\nIs that right?"_s;
        const auto last = milestoneIn(text);
        QVERIFY(last);
        QCOMPARE(last->percent.value_or(-1), 65);
        QCOMPARE(last->etaSeconds, 45 * 60);
        QCOMPARE(last->now, u"Accounts page"_s);
        QCOMPARE(withoutMilestones(text), u"The pages work.\n\nNow the tests.\nIs that right?"_s);
        // Only at the start of a line, and only with something to say.
        QVERIFY(!milestoneIn(u"The line High Raven: 65% is for the board"_s));
        QVERIFY(!milestoneIn(u"High Raven: the pages work"_s));
        QVERIFY(!milestoneIn(u"65% · 13/20"_s));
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
