#include "platform/core/AppPaths.h"
#include "platform/core/SystemFolders.h"

#include <QDir>
#include <QFile>
#include <QSet>
#include <QTemporaryDir>
#include <QTest>

using namespace highraven;

namespace
{

constexpr App kApps[] = {App::Watcher, App::Collector, App::Ui};

QStringList everyPath(const AppPaths &paths)
{
    QStringList all{paths.spoolFolder(), paths.watcherEndpointFile(), paths.webFolder(),
                    paths.webCacheFolder()};
    for (const App app : kApps)
        all << paths.dataFolder(app) << paths.configFile(app) << paths.lockFile(app)
            << paths.cacheFolder(app);
    return all;
}

} // namespace

class AppPathsTest : public QObject
{
    Q_OBJECT

private slots:
    void installedCopy();
    void testCopyStaysInItsFolder();
    void testCopySharesNothing();
    void portsOfManyFolders();
    void sameFolderWrittenInOtherWays();
    void sameMarkBeforeAndAfterTheFolderIsMade();
    void followsLinks();
    void handsTheFolderOn();
};

void AppPathsTest::installedCopy()
{
    const AppPaths paths;
    QVERIFY(!paths.isTest());
    QCOMPARE(paths.root(), QDir::cleanPath(homeFolder()) + QStringLiteral("/.highraven"));
    const AppPaths::Ports ports = paths.ports();
    QCOMPARE(ports.discovery, 47610);
    QCOMPARE(ports.collector, 47611);
    QCOMPARE(ports.watcher, 47612);
    QCOMPARE(paths.titled(QStringLiteral("High Raven")), QStringLiteral("High Raven"));
    QVERIFY(paths.arguments().isEmpty());
}

void AppPathsTest::testCopyStaysInItsFolder()
{
    const QTemporaryDir folder;
    const AppPaths paths(folder.path());
    QVERIFY(paths.isTest());
    const QStringList all = everyPath(paths);
    for (const QString &path : all)
        QVERIFY2(path.startsWith(folder.path() + QLatin1Char('/')), qPrintable(path));
    QCOMPARE(QSet<QString>(all.begin(), all.end()).size(), all.size());
    QVERIFY(paths.titled(QStringLiteral("High Raven"))
                .contains(QDir::toNativeSeparators(folder.path())));
}

void AppPathsTest::testCopySharesNothing()
{
    const QTemporaryDir first;
    const QTemporaryDir second;
    const AppPaths all[] = {AppPaths(), AppPaths(first.path()), AppPaths(second.path())};
    QSet<QString> names;
    for (const AppPaths &paths : all) {
        for (const App app : kApps)
            names << paths.oldSocketName(app) << paths.lockFile(app);
    }
    QCOMPARE(names.size(), 3 * 3 * 2);
    // macOS allows 104 characters for a socket's whole path, most of them its temporary folder's.
    QVERIFY(AppPaths().oldSocketName(App::Collector).size() < 45);
}

void AppPathsTest::portsOfManyFolders()
{
    for (int i = 0; i < 1000; ++i) {
        const AppPaths paths(QStringLiteral("/highraven-test/%1").arg(i));
        const AppPaths::Ports ports = paths.ports();
        QVERIFY(ports.discovery >= 20000 && ports.watcher < 30000);
        QCOMPARE(ports.collector, ports.discovery + 1);
        QCOMPARE(ports.watcher, ports.discovery + 2);
        QCOMPARE(ports.discovery, paths.ports().discovery);
    }
}

void AppPathsTest::sameFolderWrittenInOtherWays()
{
    const QTemporaryDir folder;
    const AppPaths paths(folder.path());
    const QStringList others{
        folder.path() + QStringLiteral("/"), folder.path() + QStringLiteral("/a/.."),
        QDir::toNativeSeparators(folder.path()), QDir::current().relativeFilePath(folder.path())};
    for (const QString &other : others) {
        const AppPaths same(other);
        QCOMPARE(same.root(), paths.root());
        QCOMPARE(same.oldSocketName(App::Ui), paths.oldSocketName(App::Ui));
        QCOMPARE(same.ports().collector, paths.ports().collector);
    }
}

void AppPathsTest::sameMarkBeforeAndAfterTheFolderIsMade()
{
    const QTemporaryDir folder;
    const AppPaths paths(folder.filePath(QStringLiteral("New/Folder")));
    const QString name = paths.oldSocketName(App::Watcher);
    const quint16 port = paths.ports().watcher;
    QVERIFY(QDir().mkpath(paths.root()));
    QCOMPARE(paths.oldSocketName(App::Watcher), name);
    QCOMPARE(paths.ports().watcher, port);
}

void AppPathsTest::followsLinks()
{
    const QTemporaryDir folder;
    const QString real = folder.filePath(QStringLiteral("real"));
    const QString link = folder.filePath(QStringLiteral("link"));
    QVERIFY(QDir().mkpath(real));
    if (!QFile::link(real, link) || QFileInfo(link).canonicalFilePath() == link)
        QSKIP("This system makes no links here");
    // On Windows QFile::link makes a shortcut, which is a file and not a folder.
    if (!QFileInfo(link + QStringLiteral("/.")).isDir())
        QSKIP("The link is not a folder to the system");
    QCOMPARE(AppPaths(link).oldSocketName(App::Ui), AppPaths(real).oldSocketName(App::Ui));
}

void AppPathsTest::handsTheFolderOn()
{
    const AppPaths paths(QStringLiteral("some folder"));
    QCOMPARE(paths.arguments(), (QStringList{QStringLiteral("--data"), paths.root()}));
    QCOMPARE(AppPaths(paths.arguments().last()).root(), paths.root());
}

QTEST_GUILESS_MAIN(AppPathsTest)
#include "tst_apppaths.moc"
