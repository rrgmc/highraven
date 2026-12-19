// What the hook says of the processes above it, against what Reporter sees of them.
#include "hook/HookAncestors.h"
#include "platform/core/ProcessIdentity.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QProcess>
#include <QTest>

#include <cstdio>

using namespace highraven;

namespace
{

constexpr char kTell[] = "--tell";

// "<id> <started> <program>" for each, the nearest first.
int tell()
{
    for (const HookProcess &process : hookAncestors()) {
        std::printf("%lld %s %s\n", static_cast<long long>(process.id), process.started.c_str(),
                    process.program.c_str());
    }
    return 0;
}

} // namespace

class HookAncestorsTest : public QObject
{
    Q_OBJECT

private slots:
    void namesWhatRunsIt();
    void theSameAsReporterSees();
    void noMoreThanAsked();
};

void HookAncestorsTest::namesWhatRunsIt()
{
    QProcess child;
    child.start(QCoreApplication::applicationFilePath(), {QString::fromLatin1(kTell)});
    QVERIFY(child.waitForFinished(60000));
    const QString parent = QString::fromUtf8(child.readLine()).trimmed();
    QCOMPARE(parent.section(u' ', 0, 0).toLongLong(), QCoreApplication::applicationPid());
    QCOMPARE(QFileInfo(parent.section(u' ', 2)).canonicalFilePath(),
             QFileInfo(QCoreApplication::applicationFilePath()).canonicalFilePath());
}

void HookAncestorsTest::theSameAsReporterSees()
{
    QCOMPARE(QString::fromStdString(hookProcessPlace()), processPlace());
    const std::vector<HookProcess> above = hookAncestors();
    QVERIFY(!above.empty());
    for (const HookProcess &process : above) {
        const ProcessLook look = lookAtProcess(process.id);
        QCOMPARE(look.state, ProcessState::Running);
        QCOMPARE(look.started, QString::fromStdString(process.started));
        QVERIFY(!process.program.empty());
    }
}

void HookAncestorsTest::noMoreThanAsked()
{
    QCOMPARE(hookAncestors(1).size(), size_t(1));
    QVERIFY(hookAncestors(0).empty());
}

int main(int argc, char *argv[])
{
    if (argc == 2 && qstrcmp(argv[1], kTell) == 0)
        return tell();
    QCoreApplication application(argc, argv);
    HookAncestorsTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_hookancestors.moc"
