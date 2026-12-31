#include "watcher/TaskList.h"

#include <QJsonArray>
#include <QTest>

using namespace highraven;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;
using Status = Task::Status;

namespace
{

const Time kStart = timeFromText(u"2026-12-18T09:00:00Z");

// "xo.!": done, in progress, to do, failed.
QString marks(const TaskList &list)
{
    QString marks;
    for (const Task &task : list.tasks())
        marks += task.status == Status::Completed    ? u'x'
                 : task.status == Status::Failed     ? u'!'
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
                      : mark == u'!' ? Status::Failed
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

TaskChange end(bool outlivesTurn = false)
{
    TaskChange change;
    change.closes = true;
    change.outlivesTurn = outlivesTurn;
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

    void isConfirmed()
    {
        TaskList list;
        QVERIFY(!list.isConfirmedBy(whole({}))); // there is none
        QVERIFY(!list.isConfirmedBy(numbered({}, 1)));
        list.apply(whole(u"xo.."_s), kStart);
        QVERIFY(list.isConfirmedBy(whole(u"xo.."_s)));
        QVERIFY(list.isConfirmedBy(numbered({}, 2)));
        QVERIFY(list.isConfirmedBy(numbered({1}, 0)));
        QVERIFY(!list.isConfirmedBy(numbered({}, 0))); // says nothing
        QVERIFY(!list.isConfirmedBy(numbered({}, 5))); // of another list
        QVERIFY(!list.isConfirmedBy(numbered({1, 9}, 2)));
        QVERIFY(!list.isConfirmedBy(end()));
        list.apply(end(), kStart);
        QVERIFY(!list.isConfirmedBy(end()));
        list.apply(whole(u"xx!"_s), kStart);
        QVERIFY(!list.isConfirmedBy(whole(u"xx!"_s))); // it is over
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
        list.apply(whole(u"x!."_s), kStart);
        QVERIFY(!list.beginTurn());
        list.apply(whole(u"x!x"_s), kStart); // nothing is left to do
        QVERIFY(list.beginTurn());
    }

    // The app ticks it off when it stops for my answer too, and the agent may go on with it in the
    // turn of the answer. One that it leaves is over at the turn after.
    void waitsForMyAnswer()
    {
        TaskList list;
        list.apply(whole(u"xo."_s), kStart);
        QVERIFY(list.apply(end(true), kStart + 1min));
        QCOMPARE(marks(list), u"xxx"_s);
        QVERIFY(!list.beginTurn());
        QCOMPARE(marks(list), u"xxx"_s);
        QVERIFY(list.apply(next(), kStart + 2min));
        QCOMPARE(marks(list), u"xxo"_s);

        list.apply(end(true), kStart + 3min);
        QVERIFY(!list.beginTurn()); // the agent answers without it
        QVERIFY(list.beginTurn());
        QVERIFY(list.isEmpty());

        list.apply(whole(u"o."_s), kStart + 4min);
        list.apply(end(true), kStart + 5min);
        list.apply(end(), kStart + 6min); // the turn of my answer ends without it
        QVERIFY(list.beginTurn());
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

        list.apply(end(true), kStart);
        again = TaskList::fromJson(list.toJson());
        QVERIFY(!again.beginTurn());
        QVERIFY(again.beginTurn());
    }

    // An agent's own words for the text and for what is done.
    void wholeLists()
    {
        const auto step = [](const QString &field, const QString &text, const QString &status) {
            return QJsonObject{{field, text}, {"status"_L1, status}};
        };
        const TaskFormat format{.text = "title"_L1, .completed = "done"_L1};
        FormatCheck check;
        TaskList list;
        list.apply(wholeList(QJsonArray{step(u"title"_s, u"a"_s, u"done"_s),
                                        step(u"title"_s, u"b"_s, u"failed"_s),
                                        step(u"title"_s, u"c"_s, u"in_progress"_s),
                                        step(u"title"_s, u"d"_s, u"pending"_s)},
                             format, check, u"why"_s),
                   kStart);
        QCOMPARE(marks(list), u"x!o."_s);
        QVERIFY(check.results().value(Reading::TaskList).isEmpty());

        for (const QJsonValue &steps :
             {QJsonValue(QJsonArray{step(u"name"_s, u"a"_s, u"done"_s)}),
              QJsonValue(QJsonArray{step(u"title"_s, u"a"_s, u"completed"_s)}), // another's word
              QJsonValue(QJsonArray{u"a"_s}), QJsonValue(QJsonObject()), QJsonValue()}) {
            list.apply(whole(u"o"_s), kStart);
            list.apply(wholeList(steps, format, check, u"why"_s), kStart);
            QVERIFY(list.isEmpty());
            QCOMPARE(check.results().value(Reading::TaskList), u"why"_s);
        }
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
