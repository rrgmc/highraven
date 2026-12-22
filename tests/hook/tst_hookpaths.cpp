#include "hook/HookOptions.h"
#include "hook/HookPaths.h"
#include "platform/core/AppPaths.h"

#include <QDir>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTest>

using namespace highraven;

namespace
{

QString text(const std::filesystem::path &path)
{
    const std::u8string bytes = path.generic_u8string();
    return QString::fromUtf8(reinterpret_cast<const char *>(bytes.data()),
                             static_cast<qsizetype>(bytes.size()));
}

} // namespace

// The hook and the Qt programs find their shared files by separate code: both must give the same.
class HookPathsTest : public QObject
{
    Q_OBJECT

private slots:
    void agrees_data();
    void agrees();
    void agreesOnTheInstalledCopy();
    void theFolderOfBefore();
    void dataWithoutAFolderGoesNowhere();
    void ignoresWhatItDoesNotKnow();
};

void HookPathsTest::agrees_data()
{
    QTest::addColumn<QString>("folder");
    const QString here = QDir::tempPath() + QStringLiteral("/highraven");
    QTest::newRow("absolute") << here;
    QTest::newRow("native separators") << QDir::toNativeSeparators(here);
    QTest::newRow("slash at the end") << here + QStringLiteral("/");
    QTest::newRow("two slashes at the end") << here + QStringLiteral("//");
    QTest::newRow("dots") << here + QStringLiteral("/a/./b/../c/..");
    QTest::newRow("relative") << QStringLiteral("some/folder");
    QTest::newRow("relative, upwards") << QStringLiteral("../folder");
    QTest::newRow("this folder") << QStringLiteral(".");
    QTest::newRow("spaces") << here + QStringLiteral("/My Folder");
    QTest::newRow("accents") << here + QString::fromUtf8("/a\xc3\xa7\xc3\xa3o \xe2\x9c\x93");
    QTest::newRow("outside the first plane") << here + QString::fromUtf8("/\xf0\x9f\x90\xa6");
    QTest::newRow("root") << QDir::rootPath();
}

void HookPathsTest::agrees()
{
    QFETCH(QString, folder);
    const HookPaths hook(HookOptions::parse({"--data", folder.toStdString()}));
    const AppPaths app(folder);
    QCOMPARE(text(hook.root()), app.root());
    // A root such as "/" or "C:/" ends in a slash, which AppPaths doubles and the system ignores.
    QCOMPARE(text(hook.spoolFolder()), QDir::cleanPath(app.spoolFolder()));
    QCOMPARE(text(hook.watcherEndpointFile()), QDir::cleanPath(app.watcherEndpointFile()));
    QCOMPARE(text(hook.settingsFile()), QDir::cleanPath(app.hookSettingsFile()));
    QCOMPARE(text(hook.watcherStartFile()), QDir::cleanPath(app.watcherStartFile()));
    QCOMPARE(text(hook.watcherLockFile()), QDir::cleanPath(app.lockFile(App::Watcher)));
}

void HookPathsTest::agreesOnTheInstalledCopy()
{
    const HookPaths hook(HookOptions::parse({}));
    const AppPaths app;
    QVERIFY(!app.root().isEmpty());
    QCOMPARE(text(hook.root()), app.root());
    QCOMPARE(text(hook.spoolFolder()), app.spoolFolder());
    QCOMPARE(text(hook.watcherEndpointFile()), app.watcherEndpointFile());
}

void HookPathsTest::dataWithoutAFolderGoesNowhere()
{
    for (const std::vector<std::string> &arguments :
         {std::vector<std::string>{"--data"}, std::vector<std::string>{"--data", ""}}) {
        const HookOptions options = HookOptions::parse(arguments);
        QVERIFY(!options.usable());
        QVERIFY(HookPaths(options).root().empty());
    }
}

void HookPathsTest::ignoresWhatItDoesNotKnow()
{
    const HookOptions options =
        HookOptions::parse({"--agent", "claude", "--from-the-future", "--data", "folder", "x"});
    QVERIFY(options.usable());
    QVERIFY(!options.version);
    QCOMPARE(options.dataFolder, std::string("folder"));
}

// Until a new program has moved it, "paused" there still counts.
void HookPathsTest::theFolderOfBefore()
{
    const QTemporaryDir root;
    HookOptions options;
    options.testMode = true;
    options.dataFolder = root.path().toStdString();
    const HookPaths hook(options);
    const auto folder = [&hook] { return QFileInfo(text(hook.settingsFile())).dir().dirName(); };
    QCOMPARE(folder(), QStringLiteral("watcher"));
    QVERIFY(QDir(root.path()).mkdir(QStringLiteral("reporter")));
    QCOMPARE(folder(), QStringLiteral("reporter"));
    QVERIFY(QDir(root.path()).mkdir(QStringLiteral("watcher")));
    QCOMPARE(folder(), QStringLiteral("watcher"));
}

QTEST_GUILESS_MAIN(HookPathsTest)
#include "tst_hookpaths.moc"
