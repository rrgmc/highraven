#include "platform/gui/GuiApplication.h"

#include <QApplication>
#include <QDir>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>

using namespace highraven;

class GuiApplicationTest : public QObject
{
    Q_OBJECT

private slots:
    void settingsStayInTheFolder();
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

QTEST_MAIN(GuiApplicationTest)
#include "tst_guiapplication.moc"
