// A test never moves a window of whoever runs it.
#include "platform/terminal/Terminal.h"

#include <QCoreApplication>
#include <QTest>

using namespace highraven;

class TerminalTest : public QObject
{
    Q_OBJECT

private slots:
    void leavesTheDesktopAlone()
    {
        const qint64 self = QCoreApplication::applicationPid();
        const ShownTerminal shown =
            showTerminal({self, lookAtProcess(self).started, processPlace()}, QString());
        QCOMPARE(shown.what, ShownTerminal::What::Nothing);
        QVERIFY(!shown.why.isEmpty());
    }
};

QTEST_GUILESS_MAIN(TerminalTest)
#include "tst_terminal.moc"
