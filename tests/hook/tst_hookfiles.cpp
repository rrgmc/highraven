// The files that the hook makes: private ones, the spool, and the claim of a start.
#include "hook/HandOver.h"
#include "hook/HookOptions.h"
#include "hook/HookPaths.h"
#include "hook/HookSpool.h"
#include "hook/HookSystem.h"
#include "platform/core/AppPaths.h"
#include "platform/core/InstanceLock.h"
#include "platform/core/PrivateFiles.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

#include <atomic>
#include <thread>
#include <vector>

using namespace highraven;

namespace
{

std::filesystem::path native(const QString &path)
{
    return std::filesystem::path(path.toStdU16String());
}

QStringList names(const QString &folder)
{
    return QDir(folder).entryList(QDir::Files | QDir::Hidden, QDir::Name);
}

// Lets everyone read it, the way each system does it.
bool open(const QString &path)
{
    return QFile::setPermissions(path, QFile::permissions(path) | QFile::ReadOther |
                                           QFile::ReadGroup | QFile::ExeOther);
}

} // namespace

class HookFilesTest : public QObject
{
    Q_OBJECT

private slots:
    void whoeverMakesTheRootMakesItPrivate_data();
    void whoeverMakesTheRootMakesItPrivate();
    void leavesAGivenFolderAsItIs_data();
    void leavesAGivenFolderAsItIs();
    void spoolsAWholeFile();
    void namesSortByTime();
    void dropsTheOldest();
    void claimsOnceInAnInterval();
    void claimsOnceAmongMany();
    void knowsWhetherReporterRuns();
    void isNeverTakenForReporter();
    void knowsTheSessionsVariables();
    void findsTheReporterToStart();
};

void HookFilesTest::whoeverMakesTheRootMakesItPrivate_data()
{
    QTest::addColumn<bool>("hookFirst");
    QTest::newRow("the hook") << true;
    QTest::newRow("a Qt program") << false;
}

void HookFilesTest::whoeverMakesTheRootMakesItPrivate()
{
    QFETCH(bool, hookFirst);
    const QTemporaryDir folder;
    // As .highraven in a home folder, which others can look into.
    QVERIFY(open(folder.path()));
    const QString root = folder.filePath(QStringLiteral(".highraven"));
    const AppPaths app(root);
    const HookPaths hook(HookOptions::parse({"--data", root.toStdString()}));

    const auto runHook = [&] { return HookSpool(hook.spoolFolder(), 1, "0f").write("{}"); };
    const auto runProgram = [&] {
        InstanceLock lock(app, App::Reporter);
        return lock.take() == InstanceLock::Result::Taken;
    };
    QVERIFY(hookFirst ? runHook() : runProgram());
    QVERIFY(isPrivate(root));
    QVERIFY(hookFirst ? runProgram() : runHook());

    for (const QString &path : {root, app.dataFolder(App::Reporter), app.spoolFolder()})
        QVERIFY2(isPrivate(path), qPrintable(path));
    QVERIFY(!isPrivate(folder.path())); // what is above was there
}

void HookFilesTest::leavesAGivenFolderAsItIs_data()
{
    whoeverMakesTheRootMakesItPrivate_data();
}

void HookFilesTest::leavesAGivenFolderAsItIs()
{
    QFETCH(bool, hookFirst);
    const QTemporaryDir folder;
    QVERIFY(open(folder.path()));
    const auto before = QFile::permissions(folder.path());
    const AppPaths app(folder.path());
    const HookPaths hook(HookOptions::parse({"--data", folder.path().toStdString()}));
    if (hookFirst) {
        QVERIFY(HookSpool(hook.spoolFolder(), 1, "0f").write("{}"));
        QVERIFY(isPrivate(app.spoolFolder()));
    } else {
        InstanceLock lock(app, App::Reporter);
        QCOMPARE(lock.take(), InstanceLock::Result::Taken);
        QVERIFY(isPrivate(app.dataFolder(App::Reporter)));
    }
    QVERIFY(!isPrivate(folder.path()));
    QCOMPARE(QFile::permissions(folder.path()), before);
}

void HookFilesTest::spoolsAWholeFile()
{
    const QTemporaryDir folder;
    const QString path = folder.filePath(QStringLiteral("spool"));
    HookSpool spool(native(path), 1234567, "00112233445566778899aabbccddeeff");
    QVERIFY(!spool.written());
    QVERIFY(spool.write("{\"a\":1}"));
    QVERIFY(spool.written());
    const QString name =
        QStringLiteral("00000000000001234567-00112233445566778899aabbccddeeff.json");
    QCOMPARE(names(path), QStringList{name});
    QVERIFY(isPrivate(path + QLatin1Char('/') + name));
    QFile file(path + QLatin1Char('/') + name);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), QByteArray("{\"a\":1}"));
    file.close();
    spool.remove();
    QCOMPARE(names(path), QStringList());
    spool.remove(); // Reporter may have been faster
}

void HookFilesTest::namesSortByTime()
{
    const std::string id(32, 'f');
    const std::string other(32, '0');
    QVERIFY(spoolFileName(9, id) < spoolFileName(10, other));
    QVERIFY(spoolFileName(999999, id) < spoolFileName(1797589800123456, other));
}

void HookFilesTest::dropsTheOldest()
{
    const QTemporaryDir folder;
    const std::string body(1000, 'x');
    for (int i = 1; i <= 10; ++i)
        QVERIFY(HookSpool(native(folder.path()), i, "a").write(body));
    QVERIFY(hookWriteFile(native(folder.filePath(QStringLiteral("started"))), "1"));
    HookSpool last(native(folder.path()), 11, "a");
    QVERIFY(last.write(body));
    last.trim(11000);
    QCOMPARE(names(folder.path()).size(), 12);
    last.trim(3500);
    QCOMPARE(names(folder.path()), (QStringList{QStringLiteral("00000000000000000009-a.json"),
                                                QStringLiteral("00000000000000000010-a.json"),
                                                QStringLiteral("00000000000000000011-a.json"),
                                                QStringLiteral("started")}));
    // Even alone it is worth more than nothing.
    last.trim(10);
    QCOMPARE(names(folder.path()).size(), 2);
}

void HookFilesTest::claimsOnceInAnInterval()
{
    const QTemporaryDir folder;
    const std::filesystem::path file = native(folder.filePath(QStringLiteral("started")));
    QVERIFY(hookClaim(file, 1000, 60));
    QVERIFY(!hookClaim(file, 1059, 60));
    QVERIFY(hookClaim(file, 1060, 60));
    QVERIFY(!hookClaim(file, 1061, 60));
    QVERIFY(hookClaim(file, 900, 60)); // the clock was set back
    QVERIFY(!hookClaim(file, 959, 60));
    QVERIFY(!hookClaim(native(folder.filePath(QStringLiteral("missing/started"))), 1000, 60));
}

void HookFilesTest::claimsOnceAmongMany()
{
    const QTemporaryDir folder;
    const std::filesystem::path file = native(folder.filePath(QStringLiteral("started")));
    for (int round = 1; round <= 20; ++round) {
        std::atomic<int> claimed = 0;
        std::vector<std::thread> threads;
        for (int i = 0; i < 8; ++i)
            threads.emplace_back([&] { claimed += hookClaim(file, round * 100, 60) ? 1 : 0; });
        for (std::thread &thread : threads)
            thread.join();
        QCOMPARE(claimed.load(), 1);
    }
}

void HookFilesTest::knowsWhetherReporterRuns()
{
    const QTemporaryDir folder;
    const AppPaths paths(folder.path());
    const std::filesystem::path file = native(paths.lockFile(App::Reporter));
    QVERIFY(!hookLockIsHeld(file)); // it has never run
    {
        InstanceLock lock(paths, App::Reporter);
        QCOMPARE(lock.take(), InstanceLock::Result::Taken);
        QVERIFY(hookLockIsHeld(file));
    }
    QVERIFY(!hookLockIsHeld(file));
    QVERIFY(QFile::exists(paths.lockFile(App::Reporter)));
}

// Reporter starts while many hooks look whether it runs.
void HookFilesTest::isNeverTakenForReporter()
{
    const QTemporaryDir folder;
    const AppPaths paths(folder.path());
    const std::filesystem::path file = native(paths.lockFile(App::Reporter));
    QVERIFY(ensurePrivateFolder(paths.dataFolder(App::Reporter)));
    std::atomic<bool> done = false;
    std::vector<std::thread> hooks;
    for (int i = 0; i < 2; ++i) {
        hooks.emplace_back([&] {
            while (!done) {
                hookLockIsHeld(file);
                std::this_thread::sleep_for(std::chrono::microseconds(200));
            }
        });
    }
    int taken = 0;
    for (int i = 0; i < 200; ++i) {
        InstanceLock lock(paths, App::Reporter);
        taken += lock.take() == InstanceLock::Result::Taken ? 1 : 0;
    }
    done = true;
    for (std::thread &hook : hooks)
        hook.join();
    QCOMPARE(taken, 200);
}

void HookFilesTest::knowsTheSessionsVariables()
{
    for (const char *name :
         {"CLAUDE_CONFIG_DIR", "CLAUDECODE", "CLAUDE_CODE_ENTRYPOINT", "CLAUDE_PROJECT_DIR",
          "CLAUDE_ENV_FILE", "ANTHROPIC_API_KEY", "CODEX_HOME", "CODEX_SESSION_ID",
          "ANTIGRAVITY_CONVERSATION_ID", "HIGHRAVEN_SUMMARY"})
        QVERIFY2(hookIsSessionVariable(name), name);
    for (const char *name : {"PATH", "HOME", "USERPROFILE", "", "=C:"})
        QVERIFY2(!hookIsSessionVariable(name), name);
}

// Reporter writes the name with Qt, and the hook reads it without.
void HookFilesTest::findsTheReporterToStart()
{
    const QTemporaryDir folder;
    const QString file = folder.filePath(QStringLiteral("start.json"));
    const auto write = [&file](const QByteArray &text) {
        QFile out(file);
        return out.open(QIODevice::WriteOnly) && out.write(text) == text.size();
    };
    const auto named = [](const QString &program) {
        return QJsonDocument(QJsonObject{{QStringLiteral("program"), program}}).toJson();
    };
    QVERIFY(hookReporterToStart(native(file)).empty());

    const QString program = folder.filePath(QString::fromUtf8("a\xc3\xa7\xc3\xa3o's reporter"));
    QVERIFY(write(named(program)));
    QVERIFY(hookReporterToStart(native(file)).empty()); // it is gone
    QFile made(program);
    QVERIFY(made.open(QIODevice::WriteOnly));
    made.close();
    QCOMPARE(hookReporterToStart(native(file)), native(program).make_preferred());
    QVERIFY(write(named(QDir::toNativeSeparators(program))));
    QCOMPARE(hookReporterToStart(native(file)), native(program).make_preferred());

    for (const QByteArray &text :
         {QByteArray("{"), QByteArray("{\"program\": 5}"), QByteArray("{}"),
          named(QStringLiteral("reporter")), named(folder.path())}) {
        QVERIFY(write(text));
        QVERIFY2(hookReporterToStart(native(file)).empty(), text);
    }
}

QTEST_GUILESS_MAIN(HookFilesTest)
#include "tst_hookfiles.moc"
