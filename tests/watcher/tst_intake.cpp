// Watcher's receiving side with invented requests and spool files. The real hook meets it in
// tests/handover.
#include "platform/core/AppPaths.h"
#include "platform/core/PrivateFiles.h"
#include "support/Wait.h"
#include "watcher/Endpoint.h"
#include "watcher/HandledIds.h"
#include "watcher/Intake.h"
#include "watcher/Spool.h"

#include <QDir>
#include <QHostAddress>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QTcpSocket>
#include <QTemporaryDir>

#include <memory>

using namespace highraven;
using namespace std::chrono_literals;

namespace
{

const QDateTime kStart = QDateTime::fromMSecsSinceEpoch(1797589800000, QTimeZone::UTC);

QString idOf(int number)
{
    return QStringLiteral("%1").arg(number, 32, 16, QLatin1Char('0'));
}

// Event `number` begins `number` seconds after kStart.
HandOver eventOf(int number)
{
    HandOver event;
    event.id = idOf(number);
    event.at = kStart.addSecs(number);
    event.agent = QStringLiteral("claude");
    event.version = QStringLiteral("1");
    event.input = {{QStringLiteral("number"), number}};
    return event;
}

struct Recorder : HandOverSink {
    Intake *intake = nullptr; // tells it at once that an event is handled, when set
    QList<int> numbers;
    QList<bool> spooled;

    void take(const HandOver &event) override
    {
        numbers.append(event.input["number"].toInt());
        spooled.append(event.spooled);
        if (intake)
            intake->handled(event.id);
    }
};

} // namespace

class IntakeTest : public QObject
{
    Q_OBJECT

private slots:
    void init();

    void givesWhatArrives();
    void emptiesTheSpoolInOrder();
    void spooledEventsGoBeforeNewerOnes();
    void saysWhenAllIsGiven();
    void looksAtTheSpoolNowAndThen();
    void givesAnEventOnce();
    void remembersAcrossARestart();
    void keepsTheFileUntilItIsHandled();
    void keepsWhatTakesLongInTheSpool();
    void spoolsWhatWasNotHandled();
    void finishesBetweenTheTwoSteps();
    void dropsWhatCannotBeRead();
    void takesAnAbandonedFile();
    void saysWhereItListens();
    void marksAStopOnPurpose();
    void keepsALimitedNumberOfIds();

private:
    QByteArray post(const HandOver &event, quint16 port);
    QStringList spoolFiles() const { return QDir(m_paths->spoolFolder()).entryList(QDir::Files); }
    QJsonObject endpoint() const;
    // Waits until the intake knows of every event that was handled. Before that, one that waited
    // for its turn can still get a copy in the spool, so an empty spool says nothing.
    static bool finishes(Intake &intake);

    std::unique_ptr<QTemporaryDir> m_folder;
    std::unique_ptr<AppPaths> m_paths;
    QString m_error;
};

void IntakeTest::init()
{
    m_folder = std::make_unique<QTemporaryDir>();
    m_paths = std::make_unique<AppPaths>(m_folder->path());
    QVERIFY(ensurePrivateFolder(m_paths->dataFolder(App::Watcher)));
    m_error.clear();
}

QJsonObject IntakeTest::endpoint() const
{
    QFile file(m_paths->watcherEndpointFile());
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object()
                                          : QJsonObject();
}

bool IntakeTest::finishes(Intake &intake)
{
    const auto done = std::make_shared<bool>(false);
    intake.afterEvents([done] { *done = true; });
    return highraven::testing::waitUntil([done] { return *done; });
}

// Posts as the hook does, and gives the answer's status.
QByteArray IntakeTest::post(const HandOver &event, quint16 port)
{
    const QByteArray body = event.toJson();
    QTcpSocket socket;
    socket.connectToHost(QHostAddress::LocalHost, port);
    socket.write("POST /hook HTTP/1.1\r\nAuthorization: Bearer " +
                 endpoint()["token"].toString().toLatin1() +
                 "\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
    return socket.waitForReadyRead(10000) ? socket.readAll().mid(9, 3) : QByteArray();
}

void IntakeTest::givesWhatArrives()
{
    Recorder sink;
    Intake intake(*m_paths, sink, {});
    sink.intake = &intake;
    QVERIFY2(intake.start(&m_error), qPrintable(m_error));
    for (int i = 1; i <= 5; ++i)
        QCOMPARE(post(eventOf(i), intake.port()), QByteArray("202"));
    QTRY_COMPARE(sink.numbers, (QList<int>{1, 2, 3, 4, 5}));
    QVERIFY(!sink.spooled.contains(true));
    QVERIFY(finishes(intake));
    QTRY_COMPARE(spoolFiles(), QStringList());
}

void IntakeTest::emptiesTheSpoolInOrder()
{
    const Spool spool(*m_paths);
    for (const int i : {7, 3, 100, 12})
        QVERIFY(spool.write(eventOf(i), &m_error));
    Recorder sink;
    Intake intake(*m_paths, sink, {});
    sink.intake = &intake;
    QVERIFY(intake.start(&m_error));
    QTRY_COMPARE(sink.numbers, (QList<int>{3, 7, 12, 100}));
    QVERIFY(!sink.spooled.contains(false));
    QTRY_COMPARE(spoolFiles(), QStringList());
}

void IntakeTest::spooledEventsGoBeforeNewerOnes()
{
    Recorder sink;
    Intake intake(*m_paths, sink, {});
    QVERIFY(intake.start(&m_error));
    QCOMPARE(post(eventOf(1), intake.port()), QByteArray("202"));
    QTRY_COMPARE(sink.numbers.size(), 1);
    // Two hooks that got no answer, and a later one that did. Nothing looks at the spool by itself.
    const Spool spool(*m_paths);
    QVERIFY(spool.write(eventOf(3), &m_error));
    QVERIFY(spool.write(eventOf(2), &m_error));
    QCOMPARE(post(eventOf(4), intake.port()), QByteArray("202"));
    QTRY_COMPARE(sink.numbers, (QList<int>{1, 2, 3, 4}));
}

// Without waiting for its next look at the spool.
void IntakeTest::saysWhenAllIsGiven()
{
    Recorder sink;
    Intake intake(*m_paths, sink, {});
    sink.intake = &intake;
    QVERIFY(intake.start(&m_error));
    int calls = 0;
    intake.afterEvents([&] { ++calls; });
    QTRY_COMPARE(calls, 1); // also with nothing there

    const Spool spool(*m_paths);
    for (int i = 1; i <= 50; ++i)
        QVERIFY(spool.write(eventOf(i), &m_error));
    qsizetype given = 0;
    intake.afterEvents([&] {
        given = sink.numbers.size();
        ++calls;
    });
    QTRY_COMPARE(calls, 2);
    QCOMPARE(given, 50);
}

void IntakeTest::looksAtTheSpoolNowAndThen()
{
    Recorder sink;
    Intake intake(*m_paths, sink, {.spoolInterval = 20ms});
    QVERIFY(intake.start(&m_error));
    for (int i = 1; i <= 3; ++i) {
        QVERIFY(Spool(*m_paths).write(eventOf(i), &m_error));
        QTRY_COMPARE(sink.numbers.size(), i);
    }
}

void IntakeTest::givesAnEventOnce()
{
    Recorder sink;
    Intake intake(*m_paths, sink, {});
    sink.intake = &intake;
    QVERIFY(intake.start(&m_error));
    QCOMPARE(post(eventOf(1), intake.port()), QByteArray("202"));
    QTRY_COMPARE(sink.numbers, QList<int>{1});
    // The answer came too late, so the hook spooled it as well.
    QVERIFY(Spool(*m_paths).write(eventOf(1), &m_error));
    QCOMPARE(post(eventOf(1), intake.port()), QByteArray("202"));
    QCOMPARE(post(eventOf(2), intake.port()), QByteArray("202"));
    QTRY_COMPARE(sink.numbers, (QList<int>{1, 2}));
    QVERIFY(finishes(intake));
    QTRY_COMPARE(spoolFiles(), QStringList());
}

void IntakeTest::remembersAcrossARestart()
{
    {
        Recorder sink;
        Intake intake(*m_paths, sink, {});
        sink.intake = &intake;
        QVERIFY(intake.start(&m_error));
        QCOMPARE(post(eventOf(1), intake.port()), QByteArray("202"));
        QTRY_COMPARE(sink.numbers, QList<int>{1});
        intake.stop();
    }
    QVERIFY(Spool(*m_paths).write(eventOf(1), &m_error));
    QVERIFY(Spool(*m_paths).write(eventOf(2), &m_error));
    Recorder sink;
    Intake intake(*m_paths, sink, {});
    sink.intake = &intake;
    QVERIFY(intake.start(&m_error));
    QTRY_COMPARE(spoolFiles(), QStringList());
    QCOMPARE(sink.numbers, QList<int>{2});
}

// A crash while an event is in hand must not lose it.
void IntakeTest::keepsTheFileUntilItIsHandled()
{
    QVERIFY(Spool(*m_paths).write(eventOf(1), &m_error));
    Recorder sink;
    Intake intake(*m_paths, sink, {.spoolInterval = 10ms});
    QVERIFY(intake.start(&m_error));
    QTRY_COMPARE(sink.numbers.size(), 1);
    // A copy of one that came over the connection stays as well, until that one is handled.
    QCOMPARE(post(eventOf(2), intake.port()), QByteArray("202"));
    QTRY_COMPARE(sink.numbers.size(), 2);
    QVERIFY(Spool(*m_paths).write(eventOf(2), &m_error));
    QTest::qWait(100); // several looks
    QCOMPARE(spoolFiles().size(), 2);
    QCOMPARE(sink.numbers, (QList<int>{1, 2}));
    intake.handled(idOf(1));
    QTRY_COMPARE(spoolFiles().size(), 1);
    intake.handled(idOf(2));
    QTRY_COMPARE(spoolFiles().size(), 0);
    QCOMPARE(sink.numbers, (QList<int>{1, 2}));
}

// Or it would be lost if Watcher were killed then.
void IntakeTest::keepsWhatTakesLongInTheSpool()
{
    Recorder recorder; // which does not finish
    Intake intake(*m_paths, recorder, {.spoolInterval = 20ms});
    QVERIFY2(intake.start(&m_error), qPrintable(m_error));
    QCOMPARE(post(eventOf(1), intake.port()), QByteArray("202"));
    // Not spoolFiles(), which has the one that is still being written as well.
    QTRY_COMPARE(Spool(*m_paths).files().size(), 1);
    const auto kept = HandOver::fromJson(*Spool::read(Spool(*m_paths).files().first()));
    QVERIFY(kept);
    QCOMPARE(kept->id, idOf(1));
    QCOMPARE(kept->at, eventOf(1).at);
    QTest::qWait(100); // several looks at the spool
    QCOMPARE(recorder.numbers, QList<int>{1});
    intake.handled(idOf(1));
    QTRY_COMPARE(spoolFiles().size(), 0);
    QCOMPARE(recorder.numbers, QList<int>{1});
}

void IntakeTest::spoolsWhatWasNotHandled()
{
    QVERIFY(Spool(*m_paths).write(eventOf(1), &m_error));
    {
        Recorder sink;
        Intake intake(*m_paths, sink, {});
        QVERIFY(intake.start(&m_error));
        for (int i = 2; i <= 4; ++i)
            QCOMPARE(post(eventOf(i), intake.port()), QByteArray("202"));
        QTRY_COMPARE(sink.numbers.size(), 4);
        intake.handled(idOf(3));
        // Answered, and on its way to the sink or not even read when the end comes.
        QCOMPARE(post(eventOf(5), intake.port()), QByteArray("202"));
        intake.stop();
        QCoreApplication::processEvents();
        QVERIFY(!sink.numbers.contains(5));
    }
    QCOMPARE(spoolFiles().size(), 4);
    Recorder sink;
    Intake intake(*m_paths, sink, {});
    QVERIFY(intake.start(&m_error));
    QTRY_COMPARE(sink.numbers, (QList<int>{1, 2, 4, 5}));
}

void IntakeTest::finishesBetweenTheTwoSteps()
{
    Recorder sink;
    Intake intake(*m_paths, sink, {});
    QVERIFY(intake.start(&m_error));
    QCOMPARE(post(eventOf(1), intake.port()), QByteArray("202"));
    QCOMPARE(post(eventOf(2), intake.port()), QByteArray("202"));
    QTRY_COMPARE(sink.numbers.size(), 2);
    intake.stopTaking(Intake::Stop::Ending);
    QCOMPARE(post(eventOf(3), intake.port()), QByteArray());
    intake.handled(idOf(1));
    intake.stop();
    QCOMPARE(spoolFiles().size(), 1);
    QVERIFY(spoolFiles().first().contains(idOf(2)));
    // Even later than that: the next start then knows it.
    intake.handled(idOf(2));
}

void IntakeTest::dropsWhatCannotBeRead()
{
    QVERIFY(ensurePrivateFolder(m_paths->spoolFolder()));
    const auto write = [&](const QString &name, const QByteArray &content) {
        QFile file(m_paths->spoolFolder() + QLatin1Char('/') + name);
        return file.open(QIODevice::WriteOnly) && file.write(content) == content.size();
    };
    QVERIFY(write(QStringLiteral("00000000000000000001-%1.json").arg(idOf(1)), "{\"id\":"));
    // Another event's content.
    QVERIFY(
        write(QStringLiteral("00000000000000000002-%1.json").arg(idOf(2)), eventOf(3).toJson()));
    QVERIFY(write(QStringLiteral("started"), "123"));
    QVERIFY(write(QStringLiteral("00000000000000000004-%1.json.tmp").arg(idOf(4)), "{"));
    QVERIFY(Spool(*m_paths).write(eventOf(5), &m_error));
    Recorder sink;
    Intake intake(*m_paths, sink, {});
    sink.intake = &intake;
    for (int i = 0; i < 2; ++i)
        QTest::ignoreMessage(QtWarningMsg,
                             QRegularExpression(QStringLiteral("Spooled event .* cannot be read")));
    QVERIFY(intake.start(&m_error));
    QTRY_COMPARE(sink.numbers, QList<int>{5});
    QTRY_COMPARE(spoolFiles().size(), 2); // not ours to judge, or still being written
}

void IntakeTest::takesAnAbandonedFile()
{
    QVERIFY(Spool(*m_paths).write(eventOf(1), &m_error));
    const QString path = m_paths->spoolFolder() + QLatin1Char('/') + spoolFiles().first();
    QVERIFY(QFile::rename(path, path + QStringLiteral(".tmp")));
    QCOMPARE(Spool(*m_paths).files().size(), 0);
    QFile file(path + QStringLiteral(".tmp"));
    QVERIFY(file.open(QIODevice::ReadWrite));
    QVERIFY(file.setFileTime(QDateTime::currentDateTimeUtc().addSecs(-120),
                             QFileDevice::FileModificationTime));
    file.close();
    Recorder sink;
    Intake intake(*m_paths, sink, {});
    sink.intake = &intake;
    QVERIFY(intake.start(&m_error));
    QTRY_COMPARE(sink.numbers, QList<int>{1});
    QTRY_COMPARE(spoolFiles(), QStringList());
}

void IntakeTest::saysWhereItListens()
{
    QString token;
    Recorder sink;
    for (int i = 0; i < 2; ++i) {
        Intake intake(*m_paths, sink, {});
        QVERIFY(intake.start(&m_error));
        QVERIFY(isPrivate(m_paths->watcherEndpointFile()));
        QCOMPARE(endpoint()["port"].toInt(), intake.port());
        QCOMPARE(endpoint()["stopped"], QJsonValue(false));
        QCOMPARE(endpoint()["token"].toString().size(), 64);
        if (i > 0)
            QVERIFY(endpoint()["token"].toString() != token); // a new one each time
        token = endpoint()["token"].toString();
    }
    // Ended without being told to: no port, and no mark.
    QCOMPARE(endpoint()["port"].toInt(), 0);
    QCOMPARE(endpoint()["stopped"], QJsonValue(false));
    QCOMPARE(endpoint()["token"].toString(), token);

    // After a crash, the next start first takes out the port, and leaves the mark of a stop.
    QVERIFY(Endpoint(*m_paths).announce(4711, &m_error));
    QVERIFY(Endpoint::forgetPort(*m_paths, &m_error));
    QCOMPARE(endpoint()["port"].toInt(), 0);
    QCOMPARE(endpoint()["stopped"], QJsonValue(false));
    QVERIFY(Endpoint(*m_paths).withdraw(true, &m_error));
    QVERIFY(Endpoint::forgetPort(*m_paths, &m_error));
    QCOMPARE(endpoint()["stopped"], QJsonValue(true));
}

void IntakeTest::marksAStopOnPurpose()
{
    Recorder sink;
    {
        Intake intake(*m_paths, sink, {});
        QVERIFY(intake.start(&m_error));
        intake.stopTaking(Intake::Stop::OnPurpose);
        intake.stop();
    }
    QCOMPARE(endpoint()["port"].toInt(), 0);
    QCOMPARE(endpoint()["stopped"], QJsonValue(true));
    Intake intake(*m_paths, sink, {});
    QVERIFY(intake.start(&m_error));
    QCOMPARE(endpoint()["stopped"], QJsonValue(false));
}

void IntakeTest::keepsALimitedNumberOfIds()
{
    {
        HandledIds ids(*m_paths, 10);
        for (int i = 1; i <= 100; ++i)
            ids.add(idOf(i));
        ids.add(idOf(100));
        QVERIFY(ids.contains(idOf(100)));
        QVERIFY(ids.contains(idOf(91)));
        QVERIFY(!ids.contains(idOf(90)));
    }
    QFile file(m_paths->dataFolder(App::Watcher) + QStringLiteral("/handled-ids"));
    QVERIFY(isPrivate(file.fileName()));
    QVERIFY(file.size() <= 33 * 20);
    // Cut in the middle by a crash.
    QVERIFY(file.open(QIODevice::Append));
    file.write("0011");
    file.close();
    HandledIds ids(*m_paths, 10);
    QVERIFY(ids.contains(idOf(100)));
    QVERIFY(ids.contains(idOf(91)));
    ids.add(idOf(101));
    QVERIFY(HandledIds(*m_paths, 10).contains(idOf(101)));
}

QTEST_GUILESS_MAIN(IntakeTest)
#include "tst_intake.moc"
