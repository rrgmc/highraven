// Finding and reading repositories, and the projects they give.
#include "platform/core/AppPaths.h"
#include "platform/core/ChildProcess.h"
#include "platform/core/PrivateFiles.h"
#include "watcher/ClaudeTools.h"
#include "watcher/GitRepository.h"
#include "watcher/OutsideFiles.h"
#include "watcher/Projects.h"
#include "watcher/ToolPaths.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#ifdef Q_OS_UNIX
#include <sys/stat.h>
#endif

using namespace highraven;
using namespace std::chrono_literals;

namespace
{

const QString kCommit1(40, u'1');
const QString kCommit2(40, u'2');
const QString kCommit3(40, u'c');

void write(const QString &path, const QString &content)
{
    QFile file(path);
    if (!QDir().mkpath(QFileInfo(path).path()) || !file.open(QIODevice::WriteOnly) ||
        file.write(content.toUtf8()) < 0)
        qFatal("cannot write %s", qPrintable(path));
}

void makeRepository(const QString &folder, const QString &branch, const QString &commit)
{
    write(folder + "/.git/HEAD", "ref: refs/heads/" + branch + "\n");
    if (!commit.isEmpty())
        write(folder + "/.git/refs/heads/" + branch, commit + "\n");
}

void makeWorktree(const QString &folder, const QString &repository, const QString &name)
{
    const QString git = repository + "/.git/worktrees/" + name;
    write(folder + "/.git", "gitdir: " + git + "\n");
    write(git + "/HEAD", "ref: refs/heads/" + name + "\n");
    write(git + "/commondir", "../..\n");
}

} // namespace

class RepositoriesTest : public QObject
{
    Q_OBJECT

private slots:
    void init();

    void readsHeads();
    void findsRepositories();
    void namesRepositories();
    void tellsWhereARepositoryIs_data();
    void tellsWhereARepositoryIs();
    void resolvesPaths();
    void readsWindowsPaths_data();
    void readsWindowsPaths();
    void followsCommands_data();
    void followsCommands();
    void findsWhatACallTouches();
    void findsWhereACommandCommits_data();
    void findsWhereACommandCommits();
    void tellsAChangeFromALook();
    void tellsWorkInAWorktreeFromALook();
    void staysAwayFromOtherServers();
    void tellsServers_data();
    void tellsServers();
    void leadsToNoOtherServer_data();
    void leadsToNoOtherServer();
    void readsNoPipesAndNoLongLines();

    void readsRemotes_data();
    void readsRemotes();
    void namesFolders();
    void remembersProjects();
    void keepsANameThatWasKnown();
    void forgetsADeletedRepository();
    void asksAgainSoonerWithoutARemote();
    void forgetsOldFolders();
    void asksTheRealGit();

private:
    QString at(const QString &path) const { return m_base + u'/' + path; }

    std::unique_ptr<QTemporaryDir> m_folder;
    QString m_base;
};

void RepositoriesTest::init()
{
    m_folder = std::make_unique<QTemporaryDir>();
    m_base = QDir(m_folder->path()).canonicalPath();
}

void RepositoriesTest::readsHeads()
{
    makeRepository(at("shop"), "fix-login", kCommit1);
    QCOMPARE(readHead(at("shop")), (GitHead{"fix-login", kCommit1}));

    // A worktree, whose branch is packed in the main repository.
    const QString tree = at("shop/.claude/worktrees/agent-1");
    write(tree + "/.git", "gitdir: ../../../.git/worktrees/agent-1\n");
    write(at("shop/.git/worktrees/agent-1/HEAD"), "ref: refs/heads/feature/cart\n");
    write(at("shop/.git/worktrees/agent-1/commondir"), "../..\n");
    write(at("shop/.git/packed-refs"), "# pack-refs with: peeled fully-peeled sorted\n" + kCommit3 +
                                           " refs/heads/cart\n" + kCommit2 +
                                           " refs/heads/feature/cart\n^" + kCommit3 + "\n");
    QCOMPARE(readHead(tree), (GitHead{"feature/cart", kCommit2}));
    // The same with a whole path.
    write(at("whole/.git"), "gitdir: " + at("shop/.git/worktrees/agent-1") + "\n");
    QCOMPARE(readHead(at("whole")), (GitHead{"feature/cart", kCommit2}));

    QVERIFY(isWorktree(tree));
    QVERIFY(isWorktree(at("whole")));
    QVERIFY(!isWorktree(at("shop")));
    // A submodule has a .git file too, but is the main checkout of its repository.
    write(at("shop/lib/.git"), "gitdir: ../.git/modules/lib\n");
    write(at("shop/.git/modules/lib/HEAD"), kCommit1 + "\n");
    QCOMPARE(readHead(at("shop/lib")), (GitHead{{}, kCommit1}));
    QVERIFY(!isWorktree(at("shop/lib")));

    write(at("detached/.git/HEAD"), kCommit3.toUpper() + "\n");
    QCOMPARE(readHead(at("detached")), (GitHead{{}, kCommit3}));
    makeRepository(at("unborn"), "main", {});
    QCOMPARE(readHead(at("unborn")), (GitHead{"main", {}}));
    write(at("link/.git/HEAD"), "ref: refs/remotes/origin/HEAD\n");
    write(at("link/.git/refs/remotes/origin/HEAD"), "ref: refs/remotes/origin/main\n");
    write(at("link/.git/refs/remotes/origin/main"), kCommit1 + "\n");
    QCOMPARE(readHead(at("link")), (GitHead{{}, kCommit1}));
    write(at("round/.git/HEAD"), "ref: refs/heads/a\n");
    write(at("round/.git/refs/heads/a"), "ref: refs/heads/a\n");
    QCOMPARE(readHead(at("round")), (GitHead{"a", {}}));
    write(at("reftable/.git/HEAD"), "ref: refs/heads/.invalid\n");
    QCOMPARE(readHead(at("reftable")), GitHead());
    write(at("outside/.git/HEAD"), "ref: refs/../../secret\n");
    write(at("outside/secret"), kCommit1);
    QCOMPARE(readHead(at("outside")).commit, QString());
    write(at("broken/.git"), "not a folder\n");
    QCOMPARE(readHead(at("broken")), GitHead());
    QVERIFY(!isWorktree(at("broken")));
    write(at("huge/.git/HEAD"), QString(5000, u'x'));
    QCOMPARE(readHead(at("huge")), GitHead());
    QCOMPARE(readHead(at("missing")), GitHead());
}

void RepositoriesTest::findsRepositories()
{
    makeRepository(at("work/shop"), "main", kCommit1);
    makeRepository(at("work/api"), "main", kCommit2);
    const QString tree = at("work/shop/.claude/worktrees/agent-1");
    write(tree + "/.git", "gitdir: x\n");
    QCOMPARE(repositoryOf(at("work")), QString());
    QCOMPARE(repositoryOf(at("work/shop")), at("work/shop"));
    QCOMPARE(repositoryOf(at("work/shop/")), at("work/shop"));
    QCOMPARE(repositoryOf(at("work/shop/src/new/b.cpp")), at("work/shop")); // not written yet
    QCOMPARE(repositoryOf(at("work/shop/.git/config")), at("work/shop"));
    QCOMPARE(repositoryOf(at("work/api/README.md")), at("work/api"));
    QCOMPARE(repositoryOf(tree + "/src/a.cpp"), tree);
    QCOMPARE(repositoryOf(QString()), QString());
    QVERIFY(isRepository(at("work/shop")));
    QVERIFY(!isRepository(at("work/shop/src")));
    // Where its .git file leads to nothing, it cannot be read, but is there.
    QVERIFY(isRepository(tree));
    QVERIFY(QDir(tree).removeRecursively());
    QVERIFY(!isRepository(tree));
    QCOMPARE(repositoryOf(tree + "/src/a.cpp"), at("work/shop"));
}

void RepositoriesTest::namesRepositories()
{
    makeRepository(at("shop"), "main", kCommit1);
    QCOMPARE(repositoryName(at("shop")), QStringLiteral("shop"));
    const QString tree = at("elsewhere/quiet-fox");
    write(tree + "/.git", "gitdir: " + at("shop/.git/worktrees/quiet-fox") + "\n");
    write(at("shop/.git/worktrees/quiet-fox/commondir"), "../..\n");
    QCOMPARE(repositoryName(tree), QStringLiteral("shop"));
    // A worktree of a bare repository.
    write(at("cart/.git"), "gitdir: " + at("cart.git/worktrees/cart") + "\n");
    write(at("cart.git/worktrees/cart/commondir"), "../..\n");
    QCOMPARE(repositoryName(at("cart")), QStringLiteral("cart"));
}

void RepositoriesTest::tellsWhereARepositoryIs_data()
{
    QTest::addColumn<QString>("repository");
    QTest::addColumn<QString>("folder");
    QTest::addColumn<QString>("nearest");
    QTest::addColumn<QString>("result");
    const QString here = QStringLiteral("/work/favorites");
    QTest::newRow("the folder") << here << here << here << ".";
    QTest::newRow("around it") << "/work" << here << "/work" << ".";
    const QString tree = QStringLiteral("/work/shop/.claude/worktrees/a");
    QTest::newRow("a worktree") << tree << tree + "/src" << tree << ".";
    QTest::newRow("around a worktree") << "/work/shop" << tree + "/src" << tree << "shop";
    QTest::newRow("inside") << here + "/shop" << here << QString() << "shop";
    QTest::newRow("deeper") << here + "/shop/.claude/worktrees/a" << here << QString()
                            << "shop/.claude/worktrees/a";
    QTest::newRow("in other letters") << "/work/Favorites/Shop" << here << QString() << "Shop";
    QTest::newRow("beside it") << "/work/api" << here << QString() << "api";
    QTest::newRow("a longer name") << here + "-old" << here << QString() << "favorites-old";
    QTest::newRow("no folder") << "/work/api" << QString() << QString() << "api";
    QTest::newRow("in the root") << "/work" << "/" << QString() << "work";
}

void RepositoriesTest::tellsWhereARepositoryIs()
{
    QFETCH(QString, repository);
    QFETCH(QString, folder);
    QFETCH(QString, nearest);
    QFETCH(QString, result);
    QCOMPARE(relativeRepository(repository, folder, nearest), result);
}

void RepositoriesTest::resolvesPaths()
{
    QCOMPARE(resolvedPath("src/../a.cpp", m_base), at("a.cpp"));
    QCOMPARE(resolvedPath(" " + at("b"), QString()), at("b"));
    QCOMPARE(resolvedPath("~/x", m_base), QDir::cleanPath(QDir::homePath() + "/x"));
    QCOMPARE(resolvedPath("~", m_base), QDir::cleanPath(QDir::homePath()));
    for (const char *path : {"", "~other/x", "$HOME/x", "%TEMP%", "a*.cpp", "a?", "`pwd`",
                             "https://example.com/a", "a\nb"})
        QVERIFY2(resolvedPath(path, m_base).isEmpty(), path);
    QVERIFY(resolvedPath("a", "relative").isEmpty());
    QVERIFY(resolvedPath("a", QString()).isEmpty());
}

void RepositoriesTest::readsWindowsPaths_data()
{
    QTest::addColumn<QString>("path");
    QTest::addColumn<QString>("result");
    QTest::newRow("a drive in Git Bash") << "/x/example/shop" << "X:/example/shop";
    QTest::newRow("only a drive") << "/x" << "X:/";
    QTest::newRow("and a slash") << "/x/" << "X:/";
    QTest::newRow("whole") << R"(Y:\example\shop)" << "Y:/example/shop";
    QTest::newRow("with slashes") << "Y:/example/shop" << "Y:/example/shop";
    QTest::newRow("no drive") << R"(\example\shop)" << "Y:/example/shop";
    QTest::newRow("no drive, with slashes") << "/example/shop" << "Y:/example/shop";
    QTest::newRow("a share") << R"(\\server\share\shop)" << "//server/share/shop";
    QTest::newRow("relative") << R"(shop\src)" << "shop/src";
}

void RepositoriesTest::readsWindowsPaths()
{
    QFETCH(QString, path);
    QFETCH(QString, result);
#ifdef _WIN32
    QCOMPARE(nativePath(path, "Y:/work"), result);
#else
    QCOMPARE(nativePath(path, "/work"), path); // written natively there
#endif
}

void RepositoriesTest::followsCommands_data()
{
    QTest::addColumn<QString>("command"); // BASE is the folder it runs in
    QTest::addColumn<QStringList>("folders");
    using Folders = QStringList;
    QTest::newRow("no folder") << "make all" << Folders{};
    QTest::newRow("cd") << "cd shop && make" << Folders{"shop"};
    QTest::newRow("quotes") << R"(cd "my shop" ; ls)" << Folders{"my shop"};
    QTest::newRow("a whole path") << "cd 'BASE/api' && git status" << Folders{"api"};
    QTest::newRow("git -C") << "git -C shop status" << Folders{"shop"};
    QTest::newRow("git -C twice") << "git -c core.pager=cat -C shop -C sub log"
                                  << Folders{"shop", "shop/sub"};
    QTest::newRow("from there") << "cd shop && git -C ../api log" << Folders{"shop", "api"};
    QTest::newRow("PowerShell") << "Set-Location -Path shop; git status" << Folders{"shop"};
    QTest::newRow("in brackets") << "(cd shop && make)" << Folders{"shop"};
    QTest::newRow("the only command in brackets") << "( cd shop)" << Folders{"shop"};
    QTest::newRow("after a pipe") << "echo hi | cd shop" << Folders{"shop"};
    QTest::newRow("back") << "cd - && cd shop" << Folders{};
    QTest::newRow("a variable") << "cd $HOME/x && cd shop" << Folders{};
    QTest::newRow("home") << "cd" << Folders{};
    QTest::newRow("not git's -C") << "git status -C shop" << Folders{};
    QTest::newRow("-C and nothing") << "git -C" << Folders{};
    QTest::newRow("only said") << "echo cd shop" << Folders{};
}

void RepositoriesTest::followsCommands()
{
    QFETCH(QString, command);
    QFETCH(QStringList, folders);
    for (QString &folder : folders)
        folder = at(folder);
    QCOMPARE(commandFolders(command.replace("BASE", m_base), m_base), folders);
}

void RepositoriesTest::findsWhatACallTouches()
{
    const QString shop = at("shop");
    const QString api = at("api");
    makeRepository(shop, "main", kCommit1);
    makeRepository(api, "main", kCommit2);
    const auto touched = [](const QString &folder, const char *tool, const QJsonObject &input) {
        return touchedRepositories(claudeCall(QString::fromLatin1(tool), input, {}), folder);
    };
    QCOMPARE(touched(m_base, "", {}), QStringList());
    QCOMPARE(touched(shop + "/src", "", {}), QStringList{shop});
    QCOMPARE(touched(m_base, "Edit", {{"file_path", "shop/main.cpp"}}), QStringList{shop});
    QCOMPARE(touched(shop, "Grep", {{"path", api}, {"notebook_path", shop + "/n.ipynb"}}),
             (QStringList{shop, api}));
    QCOMPARE(touched(m_base, "Bash", {{"command", "cd api && make"}}), QStringList{api});
    QCOMPARE(touched(m_base, "Task", {{"command", "cd api"}}), QStringList()); // not a shell's
    QCOMPARE(touched(m_base, "WebFetch", {{"path", "https://example.com/shop"}}), QStringList());
    QCOMPARE(touched(QString(), "Edit", {{"file_path", api}}), QStringList());
}

void RepositoriesTest::findsWhereACommandCommits_data()
{
    QTest::addColumn<QString>("command");
    QTest::addColumn<QStringList>("folders");
    using Folders = QStringList;
    QTest::newRow("here") << "git commit -m x" << Folders{""};
    QTest::newRow("after cd") << "cd shop && git add a && git commit -m x" << Folders{"shop"};
    QTest::newRow("with -C") << "git -c a.b=c -C shop push origin" << Folders{"shop"};
    QTest::newRow("a look") << "git -C shop status; git -C shop log" << Folders{};
    QTest::newRow("merge-base") << "git merge-base a b" << Folders{};
    QTest::newRow("only named") << "git log commit; echo git commit" << Folders{};
    QTest::newRow("one of two") << "git -C shop diff && git -C api rebase main" << Folders{"api"};
}

void RepositoriesTest::findsWhereACommandCommits()
{
    QFETCH(QString, command);
    QFETCH(QStringList, folders);
    for (QString &folder : folders)
        folder = folder.isEmpty() ? m_base : at(folder);
    QCOMPARE(committedFolders(command, m_base), folders);
}

void RepositoriesTest::tellsAChangeFromALook()
{
    const QString shop = at("shop");
    const QString api = at("api");
    makeRepository(shop, "main", kCommit1);
    makeRepository(api, "main", kCommit2);
    const auto changed = [](const QString &folder, const char *tool, const QJsonObject &input) {
        return changedRepositories(claudeCall(QString::fromLatin1(tool), input, {}), folder);
    };
    QCOMPARE(changed(shop, "", {}), QStringList());
    QCOMPARE(changed(shop, "Read", {{"file_path", api + "/a.cpp"}}), QStringList());
    QCOMPARE(changed(shop, "Edit", {{"file_path", api + "/a.cpp"}}), QStringList{api});
    QCOMPARE(changed(shop, "Edit", {{"file_path", "a.cpp"}}), QStringList{shop});
    QCOMPARE(changed(shop, "Edit", {{"file_path", m_base + "/a.txt"}}), QStringList());
    QCOMPARE(changed(shop, "Bash", {{"command", "cd " + api + " && make"}}), QStringList());
    QCOMPARE(changed(shop, "Bash", {{"command", "git commit -m x && git push"}}),
             QStringList{shop});
    QCOMPARE(changed(QString(), "Edit", {{"file_path", api}}), QStringList());
}

// To look into another worktree, which is another session's, is not to work in it.
void RepositoriesTest::tellsWorkInAWorktreeFromALook()
{
    const QString shop = at("shop");
    const QString mine = shop + "/.claude/worktrees/mine";
    const QString other = shop + "/.claude/worktrees/other";
    const QString api = at("api");
    makeRepository(shop, "main", kCommit1);
    makeRepository(api, "main", kCommit2);
    makeWorktree(mine, shop, "mine");
    makeWorktree(other, shop, "other");
    const QString apiTree = at("api-tree");
    makeWorktree(apiTree, api, "api-tree");
    QVERIFY(isSameRepository(mine, other));
    QVERIFY(isSameRepository(shop, other));
    QVERIFY(!isSameRepository(shop, api));
    QVERIFY(!isSameRepository(shop, at("nothing")));

    const auto touched = [](const QString &folder, const char *tool, const QJsonObject &input,
                            const QStringList &known) {
        return touchedRepositories(claudeCall(QString::fromLatin1(tool), input, {}), folder, known);
    };
    const QStringList knownMine{mine};
    // A look, also when the shell's cd has moved the folder there.
    QCOMPARE(touched(mine, "Bash", {{"command", "git -C " + other + " status"}}, knownMine),
             QStringList{mine});
    QCOMPARE(touched(mine, "Read", {{"file_path", other + "/a.cpp"}}, knownMine),
             QStringList{mine});
    QCOMPARE(touched(other + "/src", "Bash", {{"command", "cd " + other + "/src && ls"}}, {shop}),
             QStringList());
    QCOMPARE(touched(shop, "Bash", {{"command", "cd " + other}}, {}), QStringList{shop});
    // Work.
    QCOMPARE(touched(mine, "Edit", {{"file_path", other + "/a.cpp"}}, knownMine),
             (QStringList{mine, other}));
    QCOMPARE(touched(mine, "Bash", {{"command", "cd " + other + " && git commit -m x"}}, knownMine),
             (QStringList{mine, other}));
    QCOMPARE(touched(other, "Bash", {{"command", "git push"}}, {shop}), QStringList{other});
    QCOMPARE(touched(other, "EnterWorktree", {{"name", "other"}}, {shop}), QStringList{other});
    // Where it started, and where it has worked before.
    QCOMPARE(touched(other, "", {}, {}), QStringList{other});
    QCOMPARE(touched(shop, "Bash", {{"command", "cd " + other + " && make"}}, {shop, other}),
             (QStringList{shop, other}));
    // The main checkout, and another repository's worktree, of which nothing else is known.
    QCOMPARE(touched(mine, "Read", {{"file_path", shop + "/a.cpp"}}, knownMine),
             (QStringList{mine, shop}));
    QCOMPARE(touched(mine, "Bash", {{"command", "cd " + apiTree + " && make"}}, knownMine),
             (QStringList{mine, apiTree}));
}

// Only to look at a share signs in to its server, so a text must not be able to choose one.
void RepositoriesTest::staysAwayFromOtherServers()
{
    QElapsedTimer time;
    time.start();
    QCOMPARE(
        touchedRepositories(
            claudeCall("Read", {{"file_path", "//server.invalid/share/shop/a.cpp"}}, {}), m_base),
        QStringList());
    QVERIFY(time.elapsed() < 1000); // a name that is not there takes seconds
}

void RepositoriesTest::tellsServers_data()
{
    QTest::addColumn<QString>("path");
    QTest::addColumn<QString>("from");
    QTest::addColumn<bool>("isOther");
    const auto row = [](const char *path, const char *from, bool isOther) {
        QTest::addRow("%s from %s", path, from) << QString(path) << QString(from) << isOther;
    };
    row("C:/shop", "C:/work", false);
    row("/srv/shop", "/srv", false);
    row("", "", false);
    row("//Server/share/shop", "//server/other", false);
    row("//server/share/shop", "C:/work", true);
    row("//server/share/shop", "//another/share", true);
    row("//server@SSL@8443/share/shop", "//server/share", false);
    row("//server@SSL@8443/share/shop", "C:/work", true);
    row("//?/C:/shop", "C:/work", false);
    row("C:/shop", "//?/C:/work", false);
    row("//?/UNC/server/share", "//server/share", false);
    row("//?/UNC/server/share", "//?/C:/work", true);
    row("//?/GLOBALROOT/Device/a", "//?/C:/work", true);
    row("//./pipe/a", "C:/work", true);
    row("//./pipe/a", "//./pipe/b", true);
    row("/?\?/UNC/server/share", "C:/work", true);
    row("///server/share", "C:/work", true);
#ifdef Q_OS_WIN
    row(R"(\\server\share\shop)", "C:/work", true);
    row(R"(/\server\share\shop)", "C:/work", true);
    row(R"(\\.\pipe\a)", "C:/work", true);
#endif
}

void RepositoriesTest::tellsServers()
{
    QFETCH(QString, path);
    QFETCH(QString, from);
    QTEST(isElsewhere(path, {from}), "isOther");
}

// The files of a repository say where the rest of it is, and it may be a stranger's.
void RepositoriesTest::leadsToNoOtherServer_data()
{
    QTest::addColumn<QString>("file");
    QTest::addColumn<QString>("content");
    QTest::newRow("the .git file") << "shop/.git" << "gitdir: //server.invalid/share/git\n";
    QTest::newRow("as a long path") << "shop/.git" << "gitdir: //?/UNC/server.invalid/share/git\n";
    QTest::newRow("a pipe") << "shop/.git" << "gitdir: //./pipe/git\n";
    QTest::newRow("commondir") << "shop/.git/commondir" << "//server.invalid/share/git\n";
}

void RepositoriesTest::leadsToNoOtherServer()
{
#ifndef Q_OS_WIN
    QSKIP("only Windows has other servers in a path");
#endif
    QFETCH(QString, file);
    QFETCH(QString, content);
    write(at(file), content);
    if (file.endsWith("commondir"))
        write(at("shop/.git/HEAD"), "ref: refs/heads/main\n");
    QElapsedTimer time;
    time.start();
    QVERIFY(isRepository(at("shop"))); // it is there
    QVERIFY(leadsElsewhere(at("shop")));
    QCOMPARE(readHead(at("shop")), GitHead());
    QVERIFY(!isWorktree(at("shop")));
    QCOMPARE(repositoryName(at("shop")), "shop");
    QCOMPARE(askForRemoteWithin(at("shop"), 30s), QString()); // git would follow it
    QVERIFY(time.elapsed() < 1000);

    makeRepository(at("own"), "main", kCommit1);
    QVERIFY(!leadsElsewhere(at("own")));
    QVERIFY(!leadsElsewhere(at("nothing")));
}

void RepositoriesTest::readsNoPipesAndNoLongLines()
{
    makeRepository(at("shop"), "main", {});
    write(at("shop/.git/packed-refs"),
          QString(300'000, u'x') + "\n" + kCommit2 + " refs/heads/main\n");
    QCOMPARE(readHead(at("shop")), (GitHead{"main", kCommit2}));

#ifdef Q_OS_UNIX
    // To open one waits until somebody writes to it.
    for (const char *name : {"shop/.git/packed-refs", "shop/.git/HEAD"}) {
        QVERIFY(QFile::remove(at(name)));
        QCOMPARE(mkfifo(qPrintable(at(name)), 0600), 0);
        QVERIFY(readHead(at("shop")).commit.isEmpty());
    }
#endif
}

void RepositoriesTest::readsRemotes_data()
{
    QTest::addColumn<QString>("repository");
    QTest::addColumn<QString>("project");
    const auto row = [](const char *url, const char *repository, const char *project) {
        QTest::newRow(url) << repository << project;
    };
    const char *const shop = "github.com/example/shop";
    const char *const project = "example/shop";
    row("https://github.com/example/shop.git", shop, project);
    row("https://github.com/example/shop", shop, project);
    row("  https://github.com/example/shop.git/\n", shop, project);
    row("http://git.example/example/shop", "git.example/example/shop", project);
    row("https://GitHub.com/Example/Shop.git", "github.com/Example/Shop", "Example/Shop");
    row("https://user@github.com/example/shop", shop, project);
    row("https://user:secret@github.com/example/shop.git", shop, project);
    row("https://user:sec/ret@git.example/group/shop", "", "group/shop");
    row("https://user:sec/ret@shop", "", "");
    row("https://github.com/example/shop.git?token=secret", shop, project);
    row("https://git.example:8443/example/shop", "git.example:8443/example/shop", project);
    row("git@github.com:example/shop.git", shop, project);
    row("git@gitlab.example:group/sub/shop.git", "gitlab.example/group/sub/shop", "sub/shop");
    row("github.com:example/shop", shop, project);
    row("ssh://git@github.com/example/shop", shop, project);
    row("ssh://git@gitlab.example:2222/group/sub/shop.git", "gitlab.example/group/sub/shop",
        "sub/shop");
    row("ssh://git@[::1]:2222/example/shop", "[::1]/example/shop", project);
    row("git://git.example/example/shop.git", "git.example/example/shop", project);
    row("https://example.com/shop.git", "", "");
    row("git@github.com:shop.git", "", "");
    row("https://github.com", "", "");
    row("/srv/git/shop.git", "", "git/shop");
    row("C:\\repos\\shop", "", "");
    row("C:/repos/example/shop", "", project);
    row("file:///srv/git/shop.git", "", "git/shop");
    row("", "", "");
}

void RepositoriesTest::readsRemotes()
{
    QFETCH(QString, repository);
    QFETCH(QString, project);
    const QString url = QString::fromUtf8(QTest::currentDataTag());
    QCOMPARE(repositoryFromRemote(url), repository);
    QCOMPARE(projectFromRemote(url), project);
}

void RepositoriesTest::namesFolders()
{
    makeRepository(at("shop"), "main", kCommit1);
    QCOMPARE(projectFromFolder(at("shop/src")), QStringLiteral("shop"));
    QCOMPARE(projectFromFolder(at("notes")), QStringLiteral("notes"));
    QCOMPARE(projectFromFolder(at("notes/")), QStringLiteral("notes"));
    QCOMPARE(projectFromFolder(at("gone/.claude/worktrees/quiet-fox/src")), QStringLiteral("gone"));
    QCOMPARE(projectFromFolder(at("gone/.claude")), QStringLiteral(".claude"));
    QVERIFY(!projectFromFolder(QDir::rootPath()).isEmpty());
}

void RepositoriesTest::remembersProjects()
{
    const AppPaths paths(m_base);
    QVERIFY(ensurePrivateFolder(paths.dataFolder(App::Watcher)));
    int asked = 0;
    const auto ask = [&](const QString &) {
        ++asked;
        return std::optional(QStringLiteral("git@github.com:example/shop.git"));
    };
    const QDateTime now(QDate(2026, 12, 18), QTime(10, 0), QTimeZone::UTC);
    const Project shop{"example/shop", "github.com/example/shop"};
    {
        Projects projects(paths, ask);
        QVERIFY(!projects.known(at("shop"), now));
        QCOMPARE(projects.of(at("shop"), now), shop);
        QCOMPARE(projects.of(at("shop/"), now.addSecs(7200)), shop);
        QCOMPARE(asked, 1);
    }
    Projects projects(paths, ask); // after a restart
    QCOMPARE(projects.known(at("shop"), now.addSecs(7200)), std::optional(shop));
    QCOMPARE(projects.of(at("shop"), now.addDays(1)), shop);
    QCOMPARE(asked, 2); // after a day
}

// A git that stalls, or a worktree whose folder is gone, must not rename a session's project.
void RepositoriesTest::keepsANameThatWasKnown()
{
    const AppPaths paths(m_base);
    QVERIFY(ensurePrivateFolder(paths.dataFolder(App::Watcher)));
    std::optional<QString> remote = QStringLiteral("https://github.com/example/shop");
    Projects projects(paths, [&](const QString &) { return remote; });
    QDateTime now(QDate(2026, 12, 18), QTime(10, 0), QTimeZone::UTC);
    const Project shop = projects.of(at("folder"), now);
    now = now.addDays(2);
    remote = std::nullopt;
    QCOMPARE(projects.of(at("folder"), now), shop);
    now = now.addDays(2);
    remote = QString();
    QCOMPARE(projects.of(at("folder"), now), shop);
    now = now.addDays(2);
    remote = QStringLiteral("https://github.com/example/renamed");
    QCOMPARE(projects.of(at("folder"), now).name, QStringLiteral("example/renamed"));
    // With nothing known, a git that stalls gives no name, and one without a remote the folder's.
    remote = std::nullopt;
    QCOMPARE(projects.of(at("other"), now), Project());
    now = now.addSecs(120);
    remote = QString();
    QCOMPARE(projects.of(at("other"), now), (Project{"other", {}}));
}

// Its .git was deleted, and the folder is used for something else.
void RepositoriesTest::forgetsADeletedRepository()
{
    const AppPaths paths(m_base);
    QVERIFY(ensurePrivateFolder(paths.dataFolder(App::Watcher)));
    const QString folder = at("sketches");
    QVERIFY(QDir().mkpath(folder + "/.git"));
    int asked = 0;
    std::optional<QString> remote = QStringLiteral("https://github.com/example/shop");
    const auto ask = [&](const QString &) {
        ++asked;
        return remote;
    };
    const QDateTime now(QDate(2026, 12, 18), QTime(10, 0), QTimeZone::UTC);
    Projects projects(paths, ask);
    const Project shop = projects.of(folder, now);
    QCOMPARE(shop.name, QStringLiteral("example/shop"));

    QVERIFY(QDir(folder + "/.git").removeRecursively());
    QCOMPARE(projects.of(folder, now.addSecs(9 * 60)), shop);
    QCOMPARE(asked, 1);
    // A git that does not answer has not said that it is gone.
    remote = std::nullopt;
    QCOMPARE(projects.of(folder, now.addSecs(11 * 60)), shop);
    QCOMPARE(asked, 2);
    remote = QString();
    const Project sketches{"sketches", {}};
    QCOMPARE(projects.of(folder, now.addSecs(13 * 60)), sketches);
    QCOMPARE(asked, 3);

    Projects restarted(paths, ask);
    QCOMPARE(restarted.of(folder, now.addSecs(14 * 60)), sketches);
}

void RepositoriesTest::asksAgainSoonerWithoutARemote()
{
    const AppPaths paths(m_base);
    int asked = 0;
    std::optional<QString> remote = QString();
    Projects projects(paths, [&](const QString &) {
        ++asked;
        return remote;
    });
    QDateTime now(QDate(2026, 12, 18), QTime(10, 0), QTimeZone::UTC);
    projects.of(at("notes"), now);
    projects.of(at("notes"), now.addSecs(9 * 60));
    QCOMPARE(asked, 1);
    remote = std::nullopt;
    projects.of(at("notes"), now.addSecs(11 * 60));
    projects.of(at("notes"), now.addSecs(11 * 60 + 50));
    QCOMPARE(asked, 2);
    projects.of(at("notes"), now.addSecs(13 * 60));
    QCOMPARE(asked, 3);
}

void RepositoriesTest::forgetsOldFolders()
{
    const AppPaths paths(m_base);
    QVERIFY(ensurePrivateFolder(paths.dataFolder(App::Watcher)));
    const auto ask = [](const QString &) { return QStringLiteral("git@git.example:example/shop"); };
    Projects projects(paths, ask);
    const QDateTime now(QDate(2026, 12, 18), QTime(10, 0), QTimeZone::UTC);
    projects.of(at("old"), now);
    projects.of(at("new"), now.addDays(31));
    QFile file(paths.dataFolder(App::Watcher) + "/projects.json");
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray text = file.readAll();
    QVERIFY(text.contains("/new\""));
    QVERIFY(!text.contains("/old\""));
    QVERIFY(isPrivate(file.fileName()));
}

void RepositoriesTest::asksTheRealGit()
{
    const QString git = QStandardPaths::findExecutable("git");
    if (git.isEmpty())
        QSKIP("git is not installed");
    const QString shop = at("shop");
    QVERIFY(QDir().mkpath(shop));
    const auto run = [&](const QStringList &arguments) {
        ChildCommand command;
        command.program = git;
        command.arguments = QStringList{"-C", shop,
                                        "-c", "user.name=t",
                                        "-c", "user.email=t@example.invalid",
                                        "-c", "commit.gpgsign=false"} +
                            arguments;
        command.limit = 60s;
        return runChild(command).succeeded();
    };
    QVERIFY(run({"init", "-q"}));
    QVERIFY(run({"checkout", "-q", "-b", "fix-login"}));
    QVERIFY(run({"commit", "-q", "--allow-empty", "-m", "x"}));
    const QString tree = shop + "/.claude/worktrees/quiet-fox";
    QVERIFY(run({"worktree", "add", "-q", "-b", "cart", tree}));
    // This checks what git says, not how long Watcher waits for it, which a busy computer can
    // take more than.
    const auto askForRemote = [](const QString &folder) { return askForRemoteWithin(folder, 30s); };

    QCOMPARE(askForRemote(shop), std::optional(QString()));
    QCOMPARE(projectFromFolder(tree), QStringLiteral("shop"));
    const GitHead head = readHead(shop);
    QCOMPARE(head.branch, QStringLiteral("fix-login"));
    QCOMPARE(head.commit.size(), 40);
    QCOMPARE(readHead(tree), (GitHead{"cart", head.commit}));
    QVERIFY(isWorktree(tree));
    QVERIFY(!isWorktree(shop));
    QVERIFY(run({"pack-refs", "--all"}));
    QCOMPARE(readHead(tree), (GitHead{"cart", head.commit}));

    const QString url = QStringLiteral("git@github.com:example/shop.git");
    QVERIFY(run({"remote", "add", "origin", url}));
    QCOMPARE(askForRemote(shop), std::optional(url));
    QCOMPARE(askForRemote(tree), std::optional(url));
    // What a session inside a git hook would leave behind.
    qputenv("GIT_DIR", at("elsewhere/.git").toUtf8());
    QCOMPARE(askForRemote(shop), std::optional(url));
    qunsetenv("GIT_DIR");
    QVERIFY(QDir().mkpath(at("notes")));
    QCOMPARE(askForRemote(at("notes")), std::optional(QString()));
}

QTEST_GUILESS_MAIN(RepositoriesTest)
#include "tst_repositories.moc"
