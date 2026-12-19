#include "platform/core/PrivateFiles.h"
#include "reporter/SendQueue.h"

#include <QDir>
#include <QTemporaryDir>
#include <QTest>

#include <memory>
#include <numeric>

using namespace highraven;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

const QDateTime kNow = QDateTime::fromString(u"2026-12-18T09:00:00.000Z"_s, Qt::ISODateWithMs);

QJsonObject numbered(int number, const QDateTime &time = kNow, int padding = 0)
{
    return {{"number"_L1, number},
            {"time"_L1, time.toUTC().toString(Qt::ISODateWithMs)},
            {"padding"_L1, QString(padding, u'x')}};
}

QList<int> numbers(const SendQueue::Batch &batch)
{
    QList<int> numbers;
    for (const QJsonObject &event : batch.events)
        numbers.append(event["number"_L1].toInt());
    return numbers;
}

QList<int> range(int first, int last)
{
    QList<int> range(last - first + 1);
    std::iota(range.begin(), range.end(), first);
    return range;
}

constexpr qint64 kPlenty = 1024 * 1024;

} // namespace

class SendQueueTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void inOrder();
    void inBatches();
    void survivesARestart();
    void survivesACrash();
    void goesOnThroughManyFiles();
    void losesItsPlace();
    void dropsTheOldestWhenFull();
    void fullWhileABatchIsOnItsWay();
    void dropsWhatIsTooOld();

private:
    std::unique_ptr<SendQueue> open(const SendQueue::Limits &limits = {});
    QStringList files() const;

    std::unique_ptr<QTemporaryDir> m_folder;
};

void SendQueueTest::init()
{
    m_folder = std::make_unique<QTemporaryDir>();
}

std::unique_ptr<SendQueue> SendQueueTest::open(const SendQueue::Limits &limits)
{
    auto queue = std::make_unique<SendQueue>(m_folder->filePath(u"queue"_s), limits);
    QString error;
    if (!queue->open(&error))
        qFatal("%s", qPrintable(error));
    return queue;
}

QStringList SendQueueTest::files() const
{
    const QDir folder(m_folder->filePath(u"queue"_s));
    QStringList files;
    for (const QString &name : folder.entryList({u"*.jsonl"_s}, QDir::Files, QDir::Name))
        files.append(folder.filePath(name));
    return files;
}

void SendQueueTest::inOrder()
{
    const auto queue = open();
    QCOMPARE(queue->count(), 0);
    QVERIFY(queue->next(10, kPlenty).events.isEmpty());
    for (int i = 1; i <= 3; ++i)
        QVERIFY(queue->append(numbered(i), nullptr));
    QCOMPARE(queue->count(), 3);
    const SendQueue::Batch batch = queue->next(10, kPlenty);
    QCOMPARE(numbers(batch), range(1, 3));
    QCOMPARE(numbers(queue->next(10, kPlenty)), range(1, 3)); // still there
    QVERIFY(queue->append(numbered(4), nullptr));             // while it is on its way
    queue->remove(batch);
    QCOMPARE(queue->count(), 1);
    QCOMPARE(numbers(queue->next(10, kPlenty)), range(4, 4));
    for (const QString &file : files())
        QVERIFY(isPrivate(file));
}

void SendQueueTest::inBatches()
{
    const auto queue = open();
    for (int i = 1; i <= 5; ++i)
        QVERIFY(queue->append(numbered(i, kNow, 1000), nullptr));
    QCOMPARE(numbers(queue->next(2, kPlenty)), range(1, 2));
    QCOMPARE(numbers(queue->next(10, 2500)), range(1, 2));
    QCOMPARE(numbers(queue->next(10, 10)), range(1, 1)); // one always goes
    queue->remove(queue->next(2, kPlenty));
    queue->remove(queue->next(2, kPlenty));
    QCOMPARE(numbers(queue->next(2, kPlenty)), range(5, 5));
}

void SendQueueTest::survivesARestart()
{
    {
        const auto queue = open();
        for (int i = 1; i <= 5; ++i)
            QVERIFY(queue->append(numbered(i), nullptr));
        queue->remove(queue->next(2, kPlenty));
    }
    auto queue = open();
    QCOMPARE(queue->count(), 3);
    QVERIFY(queue->append(numbered(6), nullptr));
    const SendQueue::Batch batch = queue->next(10, kPlenty);
    QCOMPARE(numbers(batch), range(3, 6));
    queue->remove(batch);
    QCOMPARE(queue->count(), 0);
    QCOMPARE(queue->bytes(), 0);
    queue.reset();
    for (int i = 0; i < 5; ++i)
        open();
    QCOMPARE(files().size(), 1); // nothing piles up
}

void SendQueueTest::survivesACrash()
{
    {
        const auto queue = open();
        for (int i = 1; i <= 3; ++i)
            QVERIFY(queue->append(numbered(i), nullptr));
    }
    QFile torn(files().last());
    QVERIFY(torn.open(QIODevice::Append));
    torn.write("{\"number\":4,\"ti"); // the machine went off in the middle of it
    torn.close();
    const auto queue = open();
    QCOMPARE(queue->count(), 3);
    QVERIFY(queue->append(numbered(5), nullptr));
    const SendQueue::Batch batch = queue->next(10, kPlenty);
    QCOMPARE(numbers(batch), (QList<int>{1, 2, 3, 5}));
    queue->remove(batch);
    QCOMPARE(queue->count(), 0);
    QCOMPARE(files().size(), 1);
}

void SendQueueTest::goesOnThroughManyFiles()
{
    const SendQueue::Limits limits{.fileBytes = 1000};
    int sent = 0;
    {
        const auto queue = open(limits);
        for (int i = 1; i <= 100; ++i)
            QVERIFY(queue->append(numbered(i, kNow, 200), nullptr));
        QVERIFY(files().size() > 20);
        while (sent < 47) {
            const SendQueue::Batch batch = queue->next(7, kPlenty);
            QCOMPARE(numbers(batch), range(sent + 1, sent + 7));
            queue->remove(batch);
            sent += 7;
            QCOMPARE(queue->count(), 100 - sent);
        }
    }
    const auto queue = open(limits);
    QCOMPARE(queue->count(), 100 - sent);
    const SendQueue::Batch rest = queue->next(1000, kPlenty);
    QCOMPARE(numbers(rest), range(sent + 1, 100));
    queue->remove(rest);
    QCOMPARE(queue->count(), 0);
    QCOMPARE(files().size(), 1);
}

// Sending some twice is right: a collector knows them. Losing one is not.
void SendQueueTest::losesItsPlace()
{
    {
        const auto queue = open();
        for (int i = 1; i <= 3; ++i)
            QVERIFY(queue->append(numbered(i), nullptr));
        queue->remove(queue->next(2, kPlenty));
    }
    QFile place(m_folder->filePath(u"queue/sent"_s));
    QVERIFY(place.open(QIODevice::WriteOnly));
    place.write("1 7\n"); // in the middle of a line
    place.close();
    QCOMPARE(numbers(open()->next(10, kPlenty)), range(1, 3));
    QVERIFY(place.remove());
    QCOMPARE(numbers(open()->next(10, kPlenty)), range(1, 3));
}

void SendQueueTest::dropsTheOldestWhenFull()
{
    const auto queue = open({.bytes = 5000, .fileBytes = 1000});
    QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"is full"_s));
    for (int i = 1; i <= 100; ++i)
        QVERIFY(queue->append(numbered(i, kNow, 200), nullptr));
    QVERIFY(queue->bytes() <= 5000);
    const QList<int> left = numbers(queue->next(1000, kPlenty));
    QCOMPARE(left, range(left.first(), 100));
    QVERIFY(left.size() >= 10);
    QCOMPARE(queue->count(), left.size());
    QCOMPARE(queue->dropped(), 100 - left.size());
}

void SendQueueTest::fullWhileABatchIsOnItsWay()
{
    const auto queue = open({.bytes = 5000, .fileBytes = 1000});
    int last = 0;
    while (last < 15)
        QVERIFY(queue->append(numbered(++last, kNow, 200), nullptr));
    const SendQueue::Batch some = queue->next(3, kPlenty);
    const SendQueue::Batch all = queue->next(1000, kPlenty);
    while (last < 30)
        QVERIFY(queue->append(numbered(++last, kNow, 200), nullptr));
    const qint64 left = queue->count();
    queue->remove(some); // it is gone already
    QCOMPARE(queue->count(), left);
    queue->remove(all); // and of this one only a part
    QCOMPARE(queue->count(), 15);
    QCOMPARE(numbers(queue->next(1000, kPlenty)), range(16, 30));
}

void SendQueueTest::dropsWhatIsTooOld()
{
    const auto queue = open();
    QVERIFY(queue->append(numbered(1, kNow.addDays(-31)), nullptr));
    QVERIFY(queue->append(numbered(2, kNow.addDays(-30).addSecs(-1)), nullptr));
    QVERIFY(queue->append(numbered(3, kNow.addDays(-29)), nullptr));
    QVERIFY(queue->append(numbered(4, kNow), nullptr));
    queue->dropOld(kNow);
    QCOMPARE(queue->dropped(), 2);
    QCOMPARE(numbers(queue->next(10, kPlenty)), range(3, 4));
    queue->dropOld(kNow.addDays(60));
    QCOMPARE(queue->count(), 0);
}

QTEST_GUILESS_MAIN(SendQueueTest)
#include "tst_sendqueue.moc"
