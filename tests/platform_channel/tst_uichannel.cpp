// The channel to the running UI. The caller blocks, as a second start does, so it runs in a thread
// of its own here.
#include "platform/channel/Channel.h"
#include "platform/channel/UiChannel.h"
#include "support/Wait.h"

#include <QLocalSocket>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>

#include <atomic>

using namespace highraven;
using namespace std::chrono_literals;
using uichannel::Answer;

namespace
{

constexpr int longMs = 10000;

Answer sendFromThread(const AppPaths &paths, const QJsonObject &request, int timeoutMs = longMs)
{
    // Atomic for the thread sanitizer, which does not see that QThread::wait() orders the two.
    std::atomic answer = Answer::NoUi;
    const std::unique_ptr<QThread> thread(
        QThread::create([&] { answer = uichannel::send(paths, request, timeoutMs); }));
    QSignalSpy finished(thread.get(), &QThread::finished);
    thread->start();
    if (!thread->isFinished())
        finished.wait(longMs * 2);
    thread->wait();
    return answer;
}

} // namespace

class UiChannelTest : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        folder = std::make_unique<QTemporaryDir>();
        paths = std::make_unique<AppPaths>(folder->path());
        got.clear();
    }

    void sendsARequest()
    {
        UiChannelServer server(*paths, handler());
        QVERIFY2(server.listen(), qPrintable(server.errorString()));
        QCOMPARE(sendFromThread(*paths, uichannel::request(uichannel::show)), Answer::Done);
        QCOMPARE(got.size(), 1);
        QCOMPARE(got.first().value("do").toString(), QStringLiteral("show"));

        // Arguments go with it, and an action this UI does not know says so.
        const QJsonObject later = uichannel::request("openSession", {{"id", "abc"}});
        QCOMPARE(sendFromThread(*paths, later), Answer::Refused);
        QCOMPARE(got.size(), 2);
        QCOMPARE(got.last().value("id").toString(), QStringLiteral("abc"));

        // A ping only answers.
        QCOMPARE(sendFromThread(*paths, uichannel::request(uichannel::ping)), Answer::Done);
        QCOMPARE(got.size(), 2);
    }

    void nothingListens()
    {
        QCOMPARE(sendFromThread(*paths, uichannel::request(uichannel::show), 200), Answer::NoUi);

        // Another folder has another UI.
        const QTemporaryDir elsewhere;
        UiChannelServer server(AppPaths(elsewhere.path()), handler());
        QVERIFY(server.listen());
        QCOMPARE(sendFromThread(*paths, uichannel::request(uichannel::show), 200), Answer::NoUi);
        QVERIFY(got.isEmpty());
    }

    // The second start may be faster than the first one's window.
    void waitsForAUiThatStarts()
    {
        UiChannelServer server(*paths, handler());
        std::atomic answer = Answer::NoUi; // atomic as above
        const std::unique_ptr<QThread> thread(QThread::create([&] {
            answer = uichannel::send(*paths, uichannel::request(uichannel::show), longMs);
        }));
        QSignalSpy finished(thread.get(), &QThread::finished);
        thread->start();
        QTimer::singleShot(150, this, [&] { QVERIFY(server.listen()); });
        QVERIFY(finished.wait(longMs * 2));
        thread->wait();
        QCOMPARE(answer.load(), Answer::Done);
    }

    void badRequests()
    {
        UiChannelServer server(*paths, handler());
        QVERIFY(server.listen());
        for (const QByteArray &text : {QByteArray("not json\n"), QByteArray("{}\n"),
                                       QByteArray("[1]\n"), QByteArray("{\"do\":7}\n")}) {
            QLocalSocket socket;
            QVERIFY(connectToProgram(socket, *paths, App::Ui, 10s));
            QTRY_VERIFY(socket.canReadLine()); // its hello
            QVERIFY(socket.readLine().contains("\"highraven\""));
            socket.write(text);
            QTRY_VERIFY(socket.canReadLine());
            QVERIFY(socket.readLine().contains("\"ok\":false"));
        }
        QVERIFY(got.isEmpty());

        // One with no end is cut off.
        QLocalSocket socket;
        QVERIFY(connectToProgram(socket, *paths, App::Ui, 10s));
        socket.write(QByteArray(200 * 1024, 'x'));
        QTRY_COMPARE(socket.state(), QLocalSocket::UnconnectedState);
        QCOMPARE(sendFromThread(*paths, uichannel::request(uichannel::show)), Answer::Done);
    }

private:
    UiChannelServer::Handler handler()
    {
        return [this](const QString &action, const QJsonObject &request) {
            got << request;
            return action == QLatin1String(uichannel::show);
        };
    }

    std::unique_ptr<QTemporaryDir> folder;
    std::unique_ptr<AppPaths> paths;
    QList<QJsonObject> got;
};

QTEST_GUILESS_MAIN(UiChannelTest)
#include "tst_uichannel.moc"
