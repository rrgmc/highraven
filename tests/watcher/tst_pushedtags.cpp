#include "watcher/ClaudeTools.h"
#include "watcher/PushedTags.h"
#include "watcher/ToolCall.h"
#include "watcher/ToolPaths.h"

#include <QDir>
#include <QTest>

using namespace highraven;
using namespace Qt::StringLiterals;

Q_DECLARE_METATYPE(QList<TagPush>)

namespace
{

const QString kFolder = QDir::cleanPath(QDir::tempPath() + u"/code/shop"_s);
const QString kShop = u"github.com/example/shop"_s;

ToolCall shell(const QString &command, const QString &output = {}, const QString &errors = {})
{
    return claudeCall(u"Bash"_s, {{"command"_L1, command}},
                      QJsonObject{{"stdout"_L1, output}, {"stderr"_L1, errors}});
}

TagPush here(const QString &name, const QString &folder = kFolder)
{
    return {folder, name, {}};
}

TagPush at(const QString &repo, const QString &name)
{
    return {{}, name, repo};
}

} // namespace

class PushedTagsTest : public QObject
{
    Q_OBJECT

private slots:
    void findsPushes_data();
    void findsPushes();
    void knowsVersions_data();
    void knowsVersions();
    void needsAFolder();
    void staysOnTheServerOfTheSession();
};

void PushedTagsTest::findsPushes_data()
{
    QTest::addColumn<QString>("command");
    QTest::addColumn<QString>("output"); // stderr, where git writes
    QTest::addColumn<QList<TagPush>>("pushes");
    using Pushes = QList<TagPush>;
    const auto row = [](const char *name, const QString &command, const Pushes &pushes,
                        const QString &output = {}) {
        QTest::newRow(name) << command << output << pushes;
    };
    const QString newTag =
        u"To https://github.com/example/shop.git\n * [new tag]         v1.7.0 -> v1.7.0\n"_s;

    row("a release",
        u"git pull -q --ff-only origin master && git tag -a v1.7.0 -m \"v1.7.0\" 3553af5 && "
        u"git push -q origin v1.7.0 && echo tagged"_s,
        {here(u"v1.7.0"_s)});
    row("refs/tags", u"git push origin refs/tags/release-2026"_s, {here(u"release-2026"_s)});
    row("tag <name>", u"git push origin tag nightly"_s, {here(u"nightly"_s)});
    row("forced, from a commit", u"git push origin +abc123:refs/tags/v2.0.0-rc.1"_s,
        {here(u"v2.0.0-rc.1"_s)});
    row("below a folder", u"git push origin cli/v0.3.1"_s, {here(u"cli/v0.3.1"_s)});
    row("two", u"git push --atomic origin v1.0.0 v1.0.1"_s, {here(u"v1.0.0"_s), here(u"v1.0.1"_s)});
    row("--follow-tags, from the output", u"git push --follow-tags"_s, {here(u"v1.7.0"_s)}, newTag);
    row("a branch", u"git push -u origin worktree-release-1.7.0"_s, {});
    row("a branch named like a version, by refs/heads", u"git push origin refs/heads/v2"_s, {});
    row("a deletion", u"git push origin --delete v1.7.0"_s, {});
    row("a deletion by refspec", u"git push origin :refs/tags/v1.7.0"_s, {});
    row("git -C", u"git -C ../other push origin v3.0.0"_s,
        {here(u"v3.0.0"_s, QDir::cleanPath(kFolder + u"/../other"_s))});
    row("after cd", u"cd sub && git push origin v3.0.0"_s,
        {here(u"v3.0.0"_s, kFolder + u"/sub"_s)});
    const QString other = QDir::cleanPath(QDir::tempPath() + u"/code/other"_s);
    row("after cd to a variable",
        u"set -e\nR=%1; W=$R/tree\ncd $W\ngit commit -m x\ncd $R; git push -q origin main\n"
        "M=$(git rev-parse HEAD); git tag -a v1.13.0 $M; git push -q origin v1.13.0"_s.arg(other),
        {here(u"v1.13.0"_s, other)});
    row("git -C with a variable", u"R=%1; git -C \"$R\" push origin v3.0.0"_s.arg(other),
        {here(u"v3.0.0"_s, other)});
    row("a name from a variable", u"V=3.0.0; git push origin \"v$V\""_s, {here(u"v3.0.0"_s)});
    row("a name that is not known", u"git push origin \"refs/tags/v$V\""_s, {});
    row("after cd to a folder that is not known", u"cd $R && git push -q origin v3.0.0"_s, {});
    row("after cd -", u"cd - && git push -q origin v3.0.0"_s, {});
    row("after cd from a folder that is not known", u"cd $R; cd sub; git push origin v3.0.0"_s, {});
    row("known again after cd", u"cd $R; cd %1; git push origin v3.0.0"_s.arg(other),
        {here(u"v3.0.0"_s, other)});
    row("not known, but named in the output", u"cd $R && git push origin v1.7.0"_s,
        {at(kShop, u"v1.7.0"_s)}, newTag);
    row("not known, and cut from the output", u"cd $R && git push origin v1.7.0 2>&1 | tail -1"_s,
        {}, u" * [new tag]         v1.7.0 -> v1.7.0\n"_s);
    // Only to look there would sign in to that server on Windows.
    row("after cd to a server, in a file that the command writes",
        u"cat > notes.md <<'EOF'\ncd //server.invalid/share\ngit push origin v3.0.0\nEOF"_s, {});
    row("git -C on a server", u"git -C //server.invalid/share push origin v3.0.0"_s, {});
    row("on a server from a variable",
        u"R=//server.invalid/share; cd \"$R\" && git push origin v3.0.0"_s, {});
    row("on a server, but named in the output",
        u"cd //server.invalid/share && git push origin v1.7.0"_s, {at(kShop, u"v1.7.0"_s)}, newTag);
    row("another remote, named in the output", u"git push upstream v1.7.0"_s,
        {at(kShop, u"v1.7.0"_s)}, newTag);
    row("another remote, not named", u"git push -q upstream v1.7.0"_s, {});
    row("an address", u"git push git@gitlab.example:team/shop.git v1.0.0"_s,
        {at(u"gitlab.example/team/shop"_s, u"v1.0.0"_s)});
    row("in an echo", u"echo git push origin v1.0.0"_s, {});
    row("a local tag only", u"git tag v1.0.0"_s, {});
    row("an odd name", u"git push origin \"refs/tags/v1 2\""_s, {});

    row("gh release create", u"gh release create v1.7.0 --generate-notes"_s,
        {at(kShop, u"v1.7.0"_s)}, u"https://github.com/example/shop/releases/tag/v1.7.0\n"_s);
    row("gh release create, quiet", u"gh release create v1.7.0 -t \"One\" dist/app.zip"_s,
        {here(u"v1.7.0"_s)});
    row("gh release create for another repository", u"gh release create v1.7.0 -R example/other"_s,
        {});
    row("a draft", u"gh release create v1.7.0 --draft"_s, {});
    row("glab release create", u"glab release create v2.1.0 --ref main"_s,
        {at(u"gitlab.example/team/shop"_s, u"v2.1.0"_s)},
        u"https://gitlab.example/team/shop/-/releases/v2.1.0\n"_s);
    row("gh release view", u"gh release view v1.7.0"_s, {});
}

void PushedTagsTest::findsPushes()
{
    QFETCH(QString, command);
    QFETCH(QString, output);
    QFETCH(QList<TagPush>, pushes);
    // gh writes the address to stdout, git its report to stderr.
    const bool isGit = command.contains("git "_L1);
    const ToolCall call = isGit ? shell(command, {}, output) : shell(command, output);
    QCOMPARE(tagPushesOf(call, kFolder), pushes);
}

void PushedTagsTest::knowsVersions_data()
{
    QTest::addColumn<QString>("name");
    QTest::addColumn<bool>("is");
    QTest::newRow("v1") << u"v1"_s << true;
    QTest::newRow("v1.2.3") << u"v1.2.3"_s << true;
    QTest::newRow("1.2") << u"1.2"_s << true;
    QTest::newRow("a candidate") << u"v2.0.0-rc.1"_s << true;
    QTest::newRow("below a folder") << u"app/v1.0.0"_s << true;
    QTest::newRow("a plain number") << u"12"_s << false;
    QTest::newRow("a branch") << u"main"_s << false;
    QTest::newRow("a release branch") << u"release-1.7.0"_s << false;
    QTest::newRow("a word with a v") << u"vendor"_s << false;
}

void PushedTagsTest::knowsVersions()
{
    QFETCH(QString, name);
    QFETCH(bool, is);
    QCOMPARE(looksLikeVersion(name), is);
}

void PushedTagsTest::needsAFolder()
{
    QVERIFY(tagPushesOf(shell(u"git push origin v1.0.0"_s), {}).isEmpty());
    QCOMPARE(tagPushesOf(shell(u"gh release create v1.0.0"_s,
                               u"https://github.com/example/shop/releases/tag/v1.0.0"_s),
                         {}),
             (QList<TagPush>{at(kShop, u"v1.0.0"_s)}));
}

// A session that works on a server may go on there.
void PushedTagsTest::staysOnTheServerOfTheSession()
{
    const QString cwd = u"//server.invalid/share/shop"_s;
    const QString near = resolvedPath(u"//Server.invalid/share/other"_s, cwd);
    QCOMPARE(
        tagPushesOf(shell(u"cd //Server.invalid/share/other && git push origin v1.0.0"_s), cwd),
        (QList<TagPush>{here(u"v1.0.0"_s, near)}));
    QVERIFY(tagPushesOf(shell(u"cd //another.invalid/share && git push origin v1.0.0"_s), cwd)
                .isEmpty());
}

QTEST_GUILESS_MAIN(PushedTagsTest)
#include "tst_pushedtags.moc"
