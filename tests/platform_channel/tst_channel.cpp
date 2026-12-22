// How programs find each other: a name that nobody can guess or take first, and no word to a
// program of another user.
#include "platform/channel/Channel.h"
#include "platform/channel/ProgramChannel.h"
#include "platform/core/InstanceLock.h"
#include "platform/core/PrivateFiles.h"
#include "platform/core/PrivateWrite.h"
#include "support/Wait.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLocalServer>
#include <QLocalSocket>
#include <QTemporaryDir>

#include <algorithm>
#include <future>
#include <memory>
#include <vector>

using namespace highraven;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

#ifdef Q_OS_WIN
constexpr bool kIsWindows = true;
#else
constexpr bool kIsWindows = false;
#endif

QString nameIn(const AppPaths &paths)
{
    QFile file(paths.channelFile(App::Watcher));
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()).trimmed() : QString();
}

bool reaches(const AppPaths &paths)
{
    QLocalSocket socket;
    return connectToProgram(socket, paths, App::Watcher, 10s);
}

} // namespace

class ChannelTest : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        m_folder = std::make_unique<QTemporaryDir>();
        m_paths = std::make_unique<AppPaths>(m_folder->path());
    }
    void hasANewNameEachTime();
    void takesALongPath();
    void takesThePlaceOfOneThatCrashed();
    void reachesAnOlderVersion();
    void saysNothingToAnotherUser();
    void knowsTheProcess();
    void endsALongAnswer();
    void turnsAwayTooMany();
    void takesOneRequestEach();

private:
    std::unique_ptr<QTemporaryDir> m_folder;
    std::unique_ptr<AppPaths> m_paths;
};

void ChannelTest::hasANewNameEachTime()
{
    QVERIFY(!reaches(*m_paths));
    QStringList names;
    for (int i = 0; i < 2; ++i) {
        QLocalServer server;
        QString error;
        QVERIFY2(listenForPrograms(server, *m_paths, App::Watcher, &error), qPrintable(error));
        QVERIFY(isPrivate(m_paths->dataFolder(App::Watcher)));
        QVERIFY(isPrivate(m_paths->channelFile(App::Watcher)));
        names << nameIn(*m_paths);
        QVERIFY(!names.last().contains(m_paths->folderMark()));
        QVERIFY(reaches(*m_paths));
        stopListening(server);
        QVERIFY(!reaches(*m_paths));
        if (!kIsWindows)
            QVERIFY(!QFile::exists(names.last()));
    }
    QVERIFY(names.at(0) != names.at(1));
}

void ChannelTest::takesALongPath()
{
    // Longer and longer, over the limits of every system: 104 characters and 108.
    for (int length = 60; length < 130; ++length) {
        const QString root = m_folder->path() + u'/';
        const AppPaths paths(root + QString(std::max<qsizetype>(1, length - root.size()), u'x'));
        QLocalServer server;
        QString error;
        QVERIFY2(listenForPrograms(server, paths, App::Watcher, &error), qPrintable(error));
        QVERIFY2(reaches(paths), qPrintable(QString::number(length)));
        const QString name = nameIn(paths);
        stopListening(server);
        if (kIsWindows)
            continue;
        const bool isInside = name.startsWith(paths.dataFolder(App::Watcher) + u'/');
        QVERIFY2(isInside || name.startsWith("/tmp/highraven-"_L1), qPrintable(name));
        QVERIFY(isInside == QFileInfo::exists(QFileInfo(name).path())); // the other one goes too
        if (length == 60)
            QVERIFY(isInside);
        if (length == 129)
            QVERIFY(!isInside);
    }
}

void ChannelTest::takesThePlaceOfOneThatCrashed()
{
    const QString root = m_folder->path() + u'/' + QString(120, u'x');
    for (const AppPaths &paths : {*m_paths, AppPaths(root)}) {
        // What it left: a file with a name, and elsewhere than on Windows a socket.
        QString left;
        {
            QLocalServer crashed;
            QVERIFY(listenForPrograms(crashed, paths, App::Watcher, nullptr));
            left = nameIn(paths);
        } // closed without stopListening()
        if (!kIsWindows)
            QVERIFY(QFile(left).open(QIODevice::WriteOnly)); // where a socket would be
        QVERIFY(!reaches(paths));
        QFile::remove(left);
        QLocalServer server;
        QVERIFY(listenForPrograms(server, paths, App::Watcher, nullptr));
        QVERIFY(reaches(paths));
        if (left.startsWith("/tmp/highraven-"_L1))
            QVERIFY(!QFileInfo::exists(QFileInfo(left).path()));
        stopListening(server);
    }
}

void ChannelTest::reachesAnOlderVersion()
{
    QLocalServer old;
    old.setSocketOptions(QLocalServer::UserAccessOption);
    QLocalServer::removeServer(m_paths->oldSocketName(App::Watcher));
    QVERIFY(old.listen(m_paths->oldSocketName(App::Watcher)));
    // Nothing of ours runs, so whoever has that name is not asked.
    QVERIFY(!reaches(*m_paths));
    QVERIFY(!old.waitForNewConnection(0));

    InstanceLock lock(*m_paths, App::Watcher);
    QCOMPARE(lock.take(), InstanceLock::Result::Taken);
    QVERIFY(reaches(*m_paths));
    QVERIFY(old.waitForNewConnection(10000));
    delete old.nextPendingConnection();

    // Nor when the one that runs has a new name.
    QLocalServer server;
    QVERIFY(listenForPrograms(server, *m_paths, App::Watcher, nullptr));
    QVERIFY(reaches(*m_paths));
    QVERIFY(!old.waitForNewConnection(0));
    stopListening(server);
}

void ChannelTest::saysNothingToAnotherUser()
{
    if (!kIsWindows)
        QSKIP("There is no program of another user to try here");
    // Every Windows has this pipe, and its program runs as LOCAL SERVICE.
    QLocalSocket other;
    other.connectToServer(u"eventlog"_s);
    if (!other.waitForConnected(1000))
        QSKIP("The event log cannot be reached here");
    QVERIFY(!channel::isOurs(other, m_paths->dataFolder(App::Watcher)));
    other.abort();
    QVERIFY(ensurePrivateFolder(m_paths->dataFolder(App::Watcher)));
    QVERIFY(writePrivateFile(m_paths->channelFile(App::Watcher), "eventlog\n"));
    QVERIFY(!reaches(*m_paths));
}

void ChannelTest::knowsTheProcess()
{
    QLocalServer server;
    QVERIFY(listenForPrograms(server, *m_paths, App::Watcher, nullptr));
    QLocalSocket socket;
    QVERIFY(connectToProgram(socket, *m_paths, App::Watcher, 10s));
    QCOMPARE(serverProcessOf(socket), kIsWindows ? QCoreApplication::applicationPid() : 0);
    stopListening(server);
}

void ChannelTest::endsALongAnswer()
{
    QLocalServer server;
    QVERIFY(listenForPrograms(server, *m_paths, App::Watcher, nullptr));
    connect(&server, &QLocalServer::newConnection, this,
            [&server] { nextCaller(server)->write(QByteArray(3 * kLongestAnswer, 'x')); });
    QElapsedTimer clock;
    clock.start();
    auto answer = std::async(std::launch::async, [this] {
        return askProgram(*m_paths, App::Watcher, {{"do"_L1, "status"_L1}}, 10min);
    });
    QTRY_VERIFY(answer.wait_for(0ms) == std::future_status::ready);
    QVERIFY(!answer.get());
    QVERIFY(clock.durationElapsed() < 10min);
    stopListening(server);
}

void ChannelTest::turnsAwayTooMany()
{
    int asked = 0;
    ProgramChannel channel(*m_paths, App::Watcher,
                           [&asked](const QJsonObject &, const ProgramChannel::Answer &done) {
                               ++asked;
                               done({{"ok"_L1, true}});
                           });
    QVERIFY(channel.listen(nullptr));
    std::vector<std::unique_ptr<QLocalSocket>> callers;
    const auto open = [&callers] {
        return std::ranges::count_if(callers, [](const auto &socket) {
            return socket->state() == QLocalSocket::ConnectedState;
        });
    };
    for (int i = 0; i < 100; ++i) {
        callers.push_back(std::make_unique<QLocalSocket>());
        QVERIFY(connectToProgram(*callers.back(), *m_paths, App::Watcher, 10s));
        testing::handleNextEvents();
    }
    QTRY_VERIFY(open() <= 64);
    callers.clear();
    // And then takes others again.
    QVERIFY(testing::waitUntil([this] {
        auto answer = std::async(std::launch::async, [this] {
            return askProgram(*m_paths, App::Watcher, {{"do"_L1, "status"_L1}}, 10s).has_value();
        });
        while (answer.wait_for(0ms) != std::future_status::ready)
            testing::handleNextEvents();
        return answer.get();
    }));
    QCOMPARE(asked, 1);
}

void ChannelTest::takesOneRequestEach()
{
    int asked = 0;
    ProgramChannel channel(
        *m_paths, App::Watcher,
        [&asked](const QJsonObject &, const ProgramChannel::Answer &) { ++asked; });
    QVERIFY(channel.listen(nullptr));
    // One with no end is cut off.
    QLocalSocket socket;
    QVERIFY(connectToProgram(socket, *m_paths, App::Watcher, 10s));
    socket.write(QByteArray(4 * kLongestRequest, 'x'));
    QTRY_COMPARE(socket.state(), QLocalSocket::UnconnectedState);
    QCOMPARE(asked, 0);
}

QTEST_GUILESS_MAIN(ChannelTest)
#include "tst_channel.moc"
