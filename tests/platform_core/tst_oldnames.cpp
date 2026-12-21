#include "platform/core/AppPaths.h"
#include "platform/core/Autostart.h"
#include "platform/core/InstanceLock.h"
#include "platform/core/OldNames.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>

using namespace highraven;

namespace
{

class FakeAutostart : public Autostart
{
public:
    explicit FakeAutostart(State state, bool fails = false) : m_state(state), m_fails(fails) {}
    State state() const override { return m_state; }
    bool setOn(bool on, QString *error) override
    {
        if (m_fails) {
            *error = QStringLiteral("no");
            return false;
        }
        m_state = on ? State::On : State::Off;
        return true;
    }

private:
    State m_state;
    bool m_fails;
};

bool makeOld(const QTemporaryDir &root)
{
    QFile file(root.filePath(QStringLiteral("reporter/collectors.json")));
    return QDir(root.path()).mkpath(QStringLiteral("reporter")) &&
           QDir(root.path()).mkpath(QStringLiteral("cache/reporter")) &&
           file.open(QIODevice::WriteOnly) && file.write("paired") == 6;
}

} // namespace

class OldNamesTest : public QObject
{
    Q_OBJECT

private slots:
    void movesTheFolders();
    void leavesANewCopyAlone();
    void waitsForTheOldVersion();
    void signIn_data();
    void signIn();
    void aFailureKeepsTheOldEntry();
};

void OldNamesTest::movesTheFolders()
{
    const QTemporaryDir root;
    const AppPaths paths(root.path());
    QVERIFY(makeOld(root));
    QString error;
    QVERIFY2(moveOldFolders(paths, &error), qPrintable(error));
    QFile moved(paths.collectorsFile());
    QVERIFY(moved.open(QIODevice::ReadOnly));
    QCOMPARE(moved.readAll(), QByteArray("paired"));
    QVERIFY(!QFile::exists(root.filePath(QStringLiteral("reporter"))));
    QVERIFY(QFile::exists(paths.cacheFolder(App::Watcher)));
    QVERIFY(needsRenewal(paths));
    renewed(paths);
    QVERIFY(!needsRenewal(paths));

    // An old version that ran once more does not take the place of what is there.
    QVERIFY(makeOld(root));
    QVERIFY(moveOldFolders(paths, &error));
    QVERIFY(QFile::exists(root.filePath(QStringLiteral("reporter"))));
    QVERIFY(!needsRenewal(paths));
}

void OldNamesTest::leavesANewCopyAlone()
{
    const QTemporaryDir root;
    const AppPaths paths(root.path());
    QString error;
    QVERIFY(moveOldFolders(paths, &error));
    QVERIFY(QDir(root.path()).isEmpty());
}

void OldNamesTest::waitsForTheOldVersion()
{
    const QTemporaryDir root;
    const AppPaths paths(root.path());
    QVERIFY(makeOld(root));
    auto old = std::make_unique<InstanceLock>(root.filePath(QStringLiteral("reporter")));
    QCOMPARE(old->take(), InstanceLock::Result::Taken);
    bool moved = false;
    QString error;
    const std::unique_ptr<QThread> thread(
        QThread::create([&] { moved = moveOldFolders(paths, &error); }));
    thread->start();
    QVERIFY(!thread->wait(300)); // to see that nothing happens
    QVERIFY(!QFile::exists(paths.collectorsFile()));
    old.reset();
    QVERIFY(thread->wait(30000));
    QVERIFY2(moved, qPrintable(error));
    QVERIFY(QFile::exists(paths.collectorsFile()));
}

void OldNamesTest::signIn_data()
{
    using State = Autostart::State;
    QTest::addColumn<State>("old");
    QTest::addColumn<State>("now");
    QTest::addColumn<State>("after");
    QTest::newRow("none") << State::Off << State::Off << State::Off;
    QTest::newRow("on") << State::On << State::Off << State::On;
    // Its program is gone after the upgrade.
    QTest::newRow("another program") << State::Other << State::Off << State::On;
    QTest::newRow("refused") << State::Refused << State::Off << State::Off;
    QTest::newRow("the new one refused") << State::On << State::Refused << State::Refused;
}

void OldNamesTest::signIn()
{
    QFETCH(Autostart::State, old);
    QFETCH(Autostart::State, now);
    QFETCH(Autostart::State, after);
    FakeAutostart before(old);
    FakeAutostart today(now);
    QString error;
    QVERIFY(moveSignIn(before, today, &error));
    QCOMPARE(before.state(), Autostart::State::Off);
    QCOMPARE(today.state(), after);
}

void OldNamesTest::aFailureKeepsTheOldEntry()
{
    FakeAutostart before(Autostart::State::On);
    FakeAutostart today(Autostart::State::Off, true);
    QString error;
    QVERIFY(!moveSignIn(before, today, &error));
    QCOMPARE(error, QStringLiteral("no"));
    QCOMPARE(before.state(), Autostart::State::On);
}

QTEST_GUILESS_MAIN(OldNamesTest)
#include "tst_oldnames.moc"
