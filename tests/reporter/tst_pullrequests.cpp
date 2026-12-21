// Links to pull requests, and the waits on CI that a call turns on and off.
#include "reporter/CiWaits.h"
#include "reporter/ClaudeTools.h"
#include "reporter/PullRequests.h"

#include <QJsonArray>
#include <QTest>

using namespace highraven;
using Kind = CiWait::Kind;

using namespace Qt::StringLiterals;

namespace
{

const QString kPull = QStringLiteral("https://github.com/example/shop/pull/12");
const QString kMerge =
    QStringLiteral("https://gitlab.example.com/group/sub/shop/-/merge_requests/7");

ToolCall shell(const char *command, const QString &output = {}, const QString &errors = {},
               const char *tool = "Bash")
{
    return claudeCall(QString::fromLatin1(tool), {{"command", QString::fromUtf8(command)}},
                      QJsonObject{{"stdout", output}, {"stderr", errors}, {"interrupted", false}});
}

// A call of an MCP server, whose answer is a list of texts.
ToolCall server(const QString &tool, const QStringList &texts, const QJsonObject &input = {})
{
    QJsonArray answer;
    for (const QString &text : texts)
        answer.append(QJsonObject{{"type", "text"}, {"text", text}});
    return claudeCall(tool, input, answer);
}

} // namespace

class PullRequestsTest : public QObject
{
    Q_OBJECT

private slots:
    void findsLinks_data();
    void findsLinks();
    void takesFiveAtMost();
    void readsOne_data();
    void readsOne();
    void findsChanges_data();
    void findsChanges();
    void makesChanges_data();
    void makesChanges();
    void keepsTheNewestWaits();
    void findsWatches_data();
    void findsWatches();
};

void PullRequestsTest::findsLinks_data()
{
    QTest::addColumn<QString>("tool");
    QTest::addColumn<QJsonObject>("input");
    QTest::addColumn<QJsonValue>("response");
    QTest::addColumn<QStringList>("links");
    const auto row = [](const char *name, const ToolCall &call, const QStringList &links) {
        QTest::newRow(name) << call.tool << call.input << call.response << links;
    };
    row("gh pr create",
        shell("gh pr create --title \"Fix login\"",
              "\nCreating pull request for fix-login into main in example/shop\n\n" + kPull + "\n"),
        {kPull});
    row("PowerShell's line ends",
        shell("gh pr view --json url", "{\"url\":\"" + kPull + "\"}\r\n", {}, "PowerShell"),
        {kPull});
    row("in stderr", shell("gh pr create --fill", {}, "Warning: 1 change\n" + kPull + "\n"),
        {kPull});
    row("stdout before stderr",
        shell("gh pr view 13", "https://github.com/example/shop/pull/13", kPull),
        {QStringLiteral("https://github.com/example/shop/pull/13"), kPull});
    row("cut after the number",
        shell("gh pr checks 12",
              "pass\thttps://github.com/example/shop/actions/runs/9/job/8\nsee " + kPull +
                  "/files?diff=split#top\n"),
        {kPull});
    row("a push to GitHub names none",
        shell("git push -u origin fix-login", {},
              "remote:      https://github.com/example/shop/pull/new/fix-login\n"),
        {});
    row("a push to GitLab names it",
        shell("cd shop && git  push", "remote: View merge request:\nremote:   " + kMerge + "\n"),
        {kMerge});
    row("git -C", shell("git -C shop push", kMerge), {kMerge});
    row("more options of git",
        shell("git -C \"my dir\" -c push.default=current -C 'sub' push -u origin x", kMerge),
        {kMerge});
    row("git.exe", shell("Set-Location shop; git.exe push", kMerge, {}, "PowerShell"), {kMerge});
    row("git log push", shell("git log push", kMerge), {});
    row("git push-it", shell("echo git push-it", kMerge), {});
    row("another option before push", shell("git -C shop --no-pager push", kMerge), {});
    row("a new merge request is none yet",
        shell("git push",
              "https://gitlab.example.com/group/shop/-/merge_requests/new?merge_request%5Bx%5D=y"),
        {});
    row("glab, another host and port",
        shell("glab mr create --fill",
              "https://git.example.com:8443/Group/Shop/-/merge_requests/7/diffs\n"),
        {QStringLiteral("https://git.example.com:8443/Group/Shop/-/merge_requests/7")});
    row("the host in small letters",
        shell("gh pr view 3", "url:\thttps://GHE.example.com/example/shop/pull/3\n"),
        {QStringLiteral("https://ghe.example.com/example/shop/pull/3")});
    row("each once, in order",
        shell("gh pr merge 12 --squash && gh pr view 13",
              kPull + "\nhttps://github.com/example/shop/pull/13 " + kPull + "#issuecomment-1\n"),
        {kPull, QStringLiteral("https://github.com/example/shop/pull/13")});
    row("no number",
        shell("gh pr view", kPull + "abc https://github.com/example/shop/pulls/4 "
                                    "https://api.github.com/repos/example/shop/pulls/5"),
        {});
    row("another command", shell("cat notes.txt", kPull), {});
    row("a server makes one",
        server(QStringLiteral("mcp__github__create_pull_request"),
               {"{\"html_url\":\"" + kPull + "\",\"id\":\"1\"}"}),
        {kPull});
    row("with escaped slashes",
        server(QStringLiteral("mcp__github__create_pull_request"),
               {R"({"html_url":"https:\/\/github.com\/example\/shop\/pull\/12"})"}),
        {kPull});
    row("a merge request",
        server(QStringLiteral("mcp__gitlab__create_merge_request"),
               {"{\"iid\":7,\"web_url\":\"" + kMerge + "\"}"}),
        {kMerge});
    row("every text", server(QStringLiteral("mcp__github__pull_request_read"), {"Details:", kPull}),
        {kPull});
    row("to edit one does not count",
        server(QStringLiteral("mcp__github__update_pull_request"), {kPull}), {});
    row("nor to list them", server(QStringLiteral("mcp__github__list_pull_requests"), {kPull}), {});
    row("the desktop app binds one",
        server(QStringLiteral("mcp__ccd_pr__bind_pr"), {"Bound example/shop#12."},
               {{"url", kPull}}),
        {kPull});
    row("and its answer does not count",
        server(QStringLiteral("mcp__ccd_pr__bind_pr"), {kPull}, {{"pr", 12}}), {});
    row("an answer that is only a text",
        {QStringLiteral("Bash"), {{"command", "gh pr create"}}, kPull + "\n"}, {kPull});
    row("no answer", {QStringLiteral("Bash"), {{"command", "gh pr create"}}, {}}, {});
    row("another tool",
        {QStringLiteral("Read"), {{"file_path", "notes.md"}}, QJsonObject{{"content", kPull}}}, {});
}

void PullRequestsTest::findsLinks()
{
    QFETCH(QString, tool);
    QFETCH(QJsonObject, input);
    QFETCH(QJsonValue, response);
    QFETCH(QStringList, links);
    QCOMPARE(pullRequestsOf(claudeCall(tool, input, response)), links);
}

void PullRequestsTest::takesFiveAtMost()
{
    QString output;
    for (int i = 1; i <= 8; ++i)
        output += QStringLiteral("https://github.com/example/shop/pull/%1\n").arg(i);
    const QStringList links = pullRequestsOf(shell("gh pr view", output, output));
    QCOMPARE(links.size(), 5);
    QVERIFY(links.last().endsWith(u'5'));
}

void PullRequestsTest::readsOne_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<QString>("link");
    QTest::newRow("as it is") << kPull << kPull;
    QTest::newRow("space around") << "  " + kMerge + "\n" << kMerge;
    QTest::newRow("a page") << kPull + "/files" << kPull;
    QTest::newRow("a fragment") << kPull + "#note" << kPull;
    QTest::newRow("the host") << "http://GIT.example/a/b/pull/1" << "http://git.example/a/b/pull/1";
    QTest::newRow("more text") << kPull + " and" << QString();
    QTest::newRow("text before") << "see " + kPull << QString();
    QTest::newRow("a zero first") << "https://github.com/example/shop/pull/012" << QString();
    QTest::newRow("too large") << "https://github.com/example/shop/pull/1234567890" << QString();
    QTest::newRow("too long") << "https://github.com/example/" + QString(600, u'a') + "/pull/1"
                              << QString();
    QTest::newRow("no link") << "12" << QString();
    QTest::newRow("empty") << QString() << QString();
}

void PullRequestsTest::readsOne()
{
    QFETCH(QString, text);
    QFETCH(QString, link);
    QCOMPARE(pullRequestFrom(text), link);
}

void PullRequestsTest::findsChanges_data()
{
    QTest::addColumn<QString>("tool");
    QTest::addColumn<QJsonObject>("input");
    QTest::addColumn<QJsonValue>("response");
    QTest::addColumn<QList<CiWaitChange>>("changes");
    using Changes = QList<CiWaitChange>;
    const auto row = [](const char *name, const ToolCall &call, const Changes &changes) {
        QTest::newRow(name) << call.tool << call.input << call.response << changes;
    };
    const auto on = [](Kind kind, const QString &link = kUnknownPullRequest) {
        return CiWaitChange{true, {kind, link}};
    };
    const auto off = [](Kind kind, const QString &link = kUnknownPullRequest) {
        return CiWaitChange{false, {kind, link}};
    };
    const QString autoMerge = QStringLiteral("mcp__ccd_pr__set_auto_merge");
    const QString monitor = QStringLiteral("mcp__ccd_pr__set_monitor");
    const QString queued =
        QStringLiteral("Pull request example/shop#12 will be added to the merge queue for main");
    const QString merged = QStringLiteral("Squashed and merged pull request example/shop#12");

    row("auto-merge on", {autoMerge, {{"enabled", true}, {"url", kPull + "?x=1"}}, {}},
        {on(Kind::AutoMerge, kPull)});
    row("auto-merge off", {autoMerge, {{"enabled", false}, {"url", kPull}}, {}},
        {off(Kind::AutoMerge, kPull)});
    row("auto-merge, not said", {autoMerge, {{"url", kPull}}, {}}, {});
    row("auto-merge of something else",
        {autoMerge, {{"enabled", true}, {"url", "https://github.com/example/shop"}}, {}},
        {on(Kind::AutoMerge)});
    row("monitor on", {monitor, {{"auto_fix", true}, {"url", kPull}}, {}},
        {on(Kind::Monitor, kPull)});
    row("monitor off", {monitor, {{"auto_fix", false}, {"url", kPull}}, {}},
        {off(Kind::Monitor, kPull)});
    row("monitor of the comments", {monitor, {{"address_comments", true}}, {}}, {});

    row("gh --auto", shell("gh pr merge --auto --squash"), {on(Kind::AutoMerge)});
    row("gh --auto with a link", shell(qPrintable("gh pr merge " + kPull + " --auto")),
        {on(Kind::AutoMerge, kPull)});
    row("gh --auto, the link in its output", shell("gh pr merge 12 --auto", "queued " + kPull),
        {on(Kind::AutoMerge, kPull)});
    row("gh --auto=false", shell("gh pr merge --auto=false", merged), {});
    row("gh --disable-auto", shell("gh pr merge 12 --disable-auto"), {off(Kind::AutoMerge)});
    row("gh into a queue", shell("gh pr merge 12", queued), {on(Kind::MergeQueue)});
    row("gh merges at once", shell("gh pr merge 12 --squash", merged), {});
    row("after cd", shell("cd shop && gh  pr   merge --auto"), {on(Kind::AutoMerge)});
    row("gh.exe", shell("gh.exe pr merge --auto; if ($?) { echo ok }", {}, {}, "PowerShell"),
        {on(Kind::AutoMerge)});
    row("gh pr view", shell("gh pr view --json url", queued), {});
    row("in quotes", shell("echo \"gh pr merge --auto\""), {});
    row("two", shell("gh pr merge 1 --auto; gh pr merge 2 --disable-auto"),
        {on(Kind::AutoMerge), off(Kind::AutoMerge)});
    row("glab --auto-merge", shell("glab mr merge 7 --auto-merge"), {on(Kind::AutoMerge)});
    row("glab, the older name",
        shell(qPrintable("glab mr merge " + kMerge + " --when-pipeline-succeeds")),
        {on(Kind::AutoMerge, kMerge)});
    row("glab --auto-merge=false", shell("glab mr merge 7 --auto-merge=false"), {});
    row("glab merges at once", shell("glab mr merge 7"), {});
    row("glab mr view", shell("glab mr view 7 --auto-merge"), {});
    row("another tool", {QStringLiteral("Read"), {{"file_path", "x"}}, {}}, {});
}

void PullRequestsTest::findsChanges()
{
    QFETCH(QString, tool);
    QFETCH(QJsonObject, input);
    QFETCH(QJsonValue, response);
    QFETCH(QList<CiWaitChange>, changes);
    QCOMPARE(ciWaitChanges(claudeCall(tool, input, response)), changes);
}

void PullRequestsTest::makesChanges_data()
{
    QTest::addColumn<QList<CiWait>>("before");
    QTest::addColumn<QList<CiWaitChange>>("changes");
    QTest::addColumn<QList<CiWait>>("after");
    QTest::addColumn<QString>("waits");
    using Waits = QList<CiWait>;
    using Changes = QList<CiWaitChange>;
    const QString a = QStringLiteral("https://github.com/example/shop/pull/1");
    const QString b = QStringLiteral("https://github.com/example/shop/pull/2");
    const QString ci = kUnknownPullRequest;
    const CiWait autoA{Kind::AutoMerge, a};
    const CiWait autoB{Kind::AutoMerge, b};
    const CiWait autoCi{Kind::AutoMerge, ci};
    const CiWait monitorA{Kind::Monitor, a};
    const CiWait monitorB{Kind::Monitor, b};
    const CiWait queue{Kind::MergeQueue, ci};

    QTest::newRow("nothing") << Waits{} << Changes{} << Waits{} << QString();
    QTest::newRow("on") << Waits{} << Changes{{true, autoA}} << Waits{autoA} << a;
    QTest::newRow("on twice") << Waits{} << Changes{{true, autoA}, {true, autoA}} << Waits{autoA}
                              << a;
    QTest::newRow("off") << Waits{autoA} << Changes{{false, autoA}} << Waits{} << QString();
    QTest::newRow("another kind stays")
        << Waits{autoA, monitorA} << Changes{{false, monitorA}} << Waits{autoA} << a;
    QTest::newRow("another pull request stays")
        << Waits{autoA, autoB} << Changes{{false, autoB}} << Waits{autoA} << a;
    QTest::newRow("off, not said which")
        << Waits{autoA, monitorB} << Changes{{false, autoCi}} << Waits{monitorB} << b;
    QTest::newRow("off also ends an unknown one")
        << Waits{autoCi} << Changes{{false, autoA}} << Waits{} << QString();
    QTest::newRow("the newest that is known")
        << Waits{} << Changes{{true, autoA}, {true, monitorB}, {true, queue}}
        << Waits{autoA, monitorB, queue} << b;
    QTest::newRow("none is known") << Waits{} << Changes{{true, queue}} << Waits{queue} << ci;
    const CiWait run{Kind::Watch, kRunOnly};
    QTest::newRow("a run only") << Waits{run} << Changes{} << Waits{run} << kRunOnly;
    QTest::newRow("an unknown pull request wins over a run")
        << Waits{queue, run} << Changes{} << Waits{queue, run} << ci;
    QTest::newRow("a known one wins over both")
        << Waits{autoA, queue, run} << Changes{} << Waits{autoA, queue, run} << a;
}

void PullRequestsTest::makesChanges()
{
    QFETCH(QList<CiWait>, before);
    QFETCH(QList<CiWaitChange>, changes);
    QFETCH(QList<CiWait>, after);
    QFETCH(QString, waits);
    const QList<CiWait> result = withChanges(before, changes);
    QCOMPARE(result, after);
    QCOMPARE(waitedFor(result), waits);
}

void PullRequestsTest::keepsTheNewestWaits()
{
    QList<CiWaitChange> changes;
    for (int i = 1; i <= 7; ++i)
        changes.append({true, {Kind::AutoMerge, QString::number(i)}});
    const QList<CiWait> waits = withChanges({}, changes);
    QCOMPARE(waits.size(), 5);
    QCOMPARE(waits.first().pullRequest, QStringLiteral("3"));
}

void PullRequestsTest::findsWatches_data()
{
    QTest::addColumn<QString>("command");
    QTest::addColumn<QString>("waits"); // empty: none
    const QString run = kRunOnly;
    const QString ci = kUnknownPullRequest;
    const auto row = [](const char *name, const QString &command, const QString &waits) {
        QTest::newRow(name) << command << waits;
    };
    row("gh run watch", u"gh run watch 50804642539 --exit-status --interval 30 > /dev/null 2>&1; "
                        u"echo exit=$?; gh run view 50804642539 --json conclusion"_s,
        run);
    row("gh pr checks --watch", u"sleep 20; gh pr checks 21 --watch --required --interval 30"_s,
        ci);
    row("gh pr checks --watch with a link", u"gh pr checks --watch "_s + kPull, kPull);
    row("gh pr checks once", u"gh pr checks 21"_s, {});
    row("glab ci status --live", u"glab ci status --live"_s, run);
    row("glab ci status -l", u"glab ci status -l --branch main"_s, run);
    row("glab ci trace", u"glab ci trace 77"_s, run);
    row("a loop", u"until gh run view 5 --json status | grep -q completed; do sleep 30; done"_s,
        run);
    row("a loop on a pull request",
        u"while :; do gh pr view "_s + kPull + u" --json state; sleep 30; done"_s, kPull);
    row("PowerShell", u"while ($true) { gh.exe api repos/x/y/actions/runs; Start-Sleep 30 }"_s,
        run);
    row("a server", u"npm run dev"_s, {});
    row("a sleep alone", u"sleep 600"_s, {});
    row("gh alone", u"gh run list --limit 1"_s, {});
    row("a loop of something else", u"while true; do curl localhost; sleep 5; done"_s, {});
    row("nothing", QString(), {});
}

void PullRequestsTest::findsWatches()
{
    QFETCH(QString, command);
    QFETCH(QString, waits);
    const auto watch = ciWatchOf(command);
    QCOMPARE(watch.has_value(), !waits.isEmpty());
    if (watch) {
        QCOMPARE(watch->kind, Kind::Watch);
        QCOMPARE(watch->pullRequest, waits);
    }
}

QTEST_GUILESS_MAIN(PullRequestsTest)
#include "tst_pullrequests.moc"
