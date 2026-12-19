#include "ui/MainWindow.h"

#include <QDir>
#include <QTemporaryDir>
#include <QTest>

using namespace highraven;

class MainWindowTest : public QObject
{
    Q_OBJECT

private slots:
    void titleNamesATestCopy();
};

void MainWindowTest::titleNamesATestCopy()
{
    QCOMPARE(MainWindow(AppPaths()).windowTitle(), QStringLiteral("High Raven"));

    const QTemporaryDir folder;
    MainWindow window(AppPaths(folder.path()));
    QVERIFY(window.windowTitle().contains(QDir::toNativeSeparators(folder.path())));
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
}

QTEST_MAIN(MainWindowTest)
#include "tst_mainwindow.moc"
