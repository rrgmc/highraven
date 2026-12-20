#include "reporter/TaskList.h"

#include <QTest>

using namespace highraven;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;
using Status = Task::Status;

namespace
{

const Time kStart = timeFromText(u"2026-12-18T09:00:00Z");

// "xo.": done, in progress, to do.
QString marks(const TaskList &list)
{
    QString marks;
    for (const Task &task : list.tasks())
        marks += task.status == Status::Completed    ? u'x'
                 : task.status == Status::InProgress ? u'o'
                                                     : u'.';
    return marks;
}

// The same the other way round, with the texts "step 1", "step 2", ...
TaskChange whole(const QString &marks)
{
    QList<Task> tasks;
    for (const QChar mark : marks) {
        Task task;
        task.text = u"step %1"_s.arg(tasks.size() + 1);
        task.status = mark == u'x'   ? Status::Completed
                      : mark == u'o' ? Status::InProgress
                                     : Status::Pending;
        tasks.append(task);
    }
    TaskChange change;
    change.all = tasks;
    return change;
}

TaskChange next()
{
    TaskChange change;
    change.advances = true;
    return change;
}

TaskChange numbered(const QList<int> &completed, int started)
{
    TaskChange change;
    change.completed = completed;
    change.started = started;
    return change;
}

TaskChange end()
{
    TaskChange change;
    change.closes = true;
    return change;
}

} // namespace

class TaskListTest : public QObject
{
    Q_OBJECT

private slots:
    void follows()
    {
        TaskList list;
        QVERIFY(!list.apply(next(), kStart)); // of a list that was never seen
        QVERIFY(list.isEmpty());
        QVERIFY(list.apply(whole(u"o..."_s), kStart));
        QVERIFY(!list.apply(whole(u"o..."_s), kStart + 1min)); // nor does the step begin again
        QVERIFY(list.apply(next(), kStart + 2min));
        QCOMPARE(marks(list), u"xo.."_s);
        QVERIFY(list.tasks()[1].startedAt == kStart + 2min);
        QVERIFY(!isSet(list.tasks()[0].startedAt));
        QVERIFY(list.apply(numbered({2, 3}, 4), kStart + 3min));
        QCOMPARE(marks(list), u"xxxo"_s);
        QVERIFY(list.apply(next(), kStart + 4min));
        QCOMPARE(marks(list), u"xxxx"_s);
        QVERIFY(!list.apply(next(), kStart + 5min));
        QVERIFY(!list.apply(numbered({0, 9, -1}, 9), kStart + 5min));
        QVERIFY(list.apply(whole({}), kStart + 6min));
        QVERIFY(list.isEmpty());
    }

    // What the app ticks off at the end is not forgotten: the agent can go on with the list.
    void closesAndGoesOn()
    {
        TaskList list;
        list.apply(whole(u"xo.."_s), kStart);
        QVERIFY(list.apply(end(), kStart + 1min));
        QCOMPARE(marks(list), u"xxxx"_s);
        QVERIFY(list.apply(next(), kStart + 2min));
        QCOMPARE(marks(list), u"xxo."_s);
    }

    void anotherTurn()
    {
        TaskList list;
        QVERIFY(!list.beginTurn());
        list.apply(whole(u"xo."_s), kStart);
        QVERIFY(!list.beginTurn()); // it stopped to ask, and goes on
        QCOMPARE(marks(list), u"xo."_s);
        list.apply(end(), kStart);
        QVERIFY(list.beginTurn());
        QVERIFY(list.isEmpty());
    }

    void survivesARestart()
    {
        TaskList list;
        list.apply(whole(u"xo."_s), kStart);
        list.apply(end(), kStart);
        TaskList again = TaskList::fromJson(list.toJson());
        QCOMPARE(marks(again), u"xxx"_s);
        again.apply(next(), kStart + 1min);
        QCOMPARE(marks(again), u"xxo"_s);
    }

    void isNeverEndless()
    {
        TaskList list;
        list.apply(whole(QString(100, u'.')), kStart);
        QCOMPARE(list.tasks().size(), kMaxTasks);
    }
};

QTEST_GUILESS_MAIN(TaskListTest)
#include "tst_tasklist.moc"
