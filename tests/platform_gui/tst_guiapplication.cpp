#include "platform/gui/GuiApplication.h"

#include "mirante/look/MacLook.h"
#include "platform/gui/Desktop.h"

#include <QApplication>
#include <QDialog>
#include <QDir>
#include <QIcon>
#include <QSettings>
#include <QSysInfo>
#include <QTemporaryDir>
#include <QTest>

using namespace highraven;

class GuiApplicationTest : public QObject
{
    Q_OBJECT

private slots:
    void settingsStayInTheFolder();
    void windowsHaveTheIcon();
    void eachProgramHasItsDesktopFile();
    void findsProgramsForLinks();
};

void GuiApplicationTest::settingsStayInTheFolder()
{
    const QTemporaryDir folder;
    const AppPaths paths(folder.path());
    setUpGuiApplication(paths, App::Ui);
    QVERIFY(
        QApplication::applicationDisplayName().contains(QDir::toNativeSeparators(folder.path())));

    QSettings settings;
    // Before anything is written, or a failure would leave it in the user's own settings.
    QVERIFY2(QDir::fromNativeSeparators(settings.fileName())
                 .startsWith(paths.dataFolder(App::Ui) + QLatin1Char('/')),
             qPrintable(settings.fileName()));
    settings.setValue(QStringLiteral("key"), 1);
    settings.sync();
    QCOMPARE(settings.status(), QSettings::NoError);
    QVERIFY(QFile::exists(settings.fileName()));
}

void GuiApplicationTest::windowsHaveTheIcon()
{
    const QTemporaryDir folder;
    setUpGuiApplication(AppPaths(folder.path()), App::Ui);
    const QWidget window;
    const QDialog dialog;
    if (mirante::macLook()) { // an icon here would take the bundle's place in the Dock
        QVERIFY(window.windowIcon().isNull());
        return;
    }
    for (const QWidget *widget : {&window, static_cast<const QWidget *>(&dialog)}) {
        // Those of the title bar and of the taskbar, each drawn for its size.
        for (const int size : {16, 20, 24, 32, 48})
            QVERIFY(widget->windowIcon().availableSizes().contains(QSize(size, size)));
    }
}

void GuiApplicationTest::eachProgramHasItsDesktopFile()
{
    const QTemporaryDir folder;
    QStringList names;
    for (const App app : {App::Ui, App::Watcher}) { // the collector has no window
        setUpGuiApplication(AppPaths(folder.path()), app);
        const QString name = QGuiApplication::desktopFileName();
        names.append(name);
        QVERIFY2(QFile::exists(QStringLiteral(HIGHRAVEN_DESKTOP_FILES "/%1.desktop").arg(name)),
                 qPrintable(name));
    }
    QCOMPARE(names.removeDuplicates(), 0);
}

void GuiApplicationTest::findsProgramsForLinks()
{
    QVERIFY(!desktop::hasProgramFor(QStringLiteral("highraven-no-such-scheme")));
    // Every Windows and Mac has a browser. On Linux it is not looked up.
    const bool looks = QSysInfo::kernelType() != QStringLiteral("linux");
    QCOMPARE(desktop::hasProgramFor(QStringLiteral("https")), looks);
}

QTEST_MAIN(GuiApplicationTest)
#include "tst_guiapplication.moc"
