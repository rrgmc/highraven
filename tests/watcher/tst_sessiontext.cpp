// Titles, questions and other texts that leave the machine.
#include "watcher/AntigravityTools.h"
#include "watcher/ClaudeTools.h"
#include "watcher/CodexTools.h"
#include "watcher/Questions.h"
#include "watcher/ShellCommand.h"
#include "watcher/Text.h"

#include <QDir>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QTest>

using namespace highraven;
using namespace Qt::StringLiterals;

class SessionTextTest : public QObject
{
    Q_OBJECT

private slots:
    void shortens_data();
    void shortens();
    void makesOneLine();
    void takesLocalPathsOut_data();
    void takesLocalPathsOut();
    void makesTitles_data();
    void makesTitles();
    void aTitleGivesItself();
    void longPromptsAreQuick();
    void hidesSecrets_data();
    void hidesSecrets();
    void noTextLeavesWithASecret();
    void findsWhatIsAsked_data();
    void findsWhatIsAsked();
    void findsTheQuestionOfAReply_data();
    void findsTheQuestionOfAReply();
    void splitsCommands_data();
    void splitsCommands();
    void fillsInVariables_data();
    void fillsInVariables();
    void readsCommandNames();
};

void SessionTextTest::shortens_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<QString>("result"); // at most 5 characters
    const auto row = [](const char *name, const char8_t *text, const char8_t *result) {
        QTest::newRow(name) << QString::fromUtf8(text) << QString::fromUtf8(result);
    };
    row("empty", u8"", u8"");
    row("short", u8"  ab \n", u8"ab");
    row("just fits", u8"abcde", u8"abcde");
    row("one too many", u8"abcdef", u8"abcd…");
    row("cut at a space", u8"abc def", u8"abc…");
    row("characters of two places fit", u8"🐦🐦🐦🐦🐦", u8"🐦🐦🐦🐦🐦");
    row("and are not cut in half", u8"🐦🐦🐦🐦🐦🐦", u8"🐦🐦🐦🐦…");
}

void SessionTextTest::shortens()
{
    QFETCH(QString, text);
    QFETCH(QString, result);
    QCOMPARE(shortened(text, 5), result);
    QCOMPARE(shortened(result, 5), result);
}

void SessionTextTest::makesOneLine()
{
    QCOMPARE(cleanLine(QStringLiteral("  a\r\n\tb   c ")), QStringLiteral("a b c"));
    const QString line = cleanLine(QString(1000, u'x'));
    QCOMPARE(line.size(), kMaxLine);
    QVERIFY(line.endsWith(u'…'));
}

void SessionTextTest::takesLocalPathsOut_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<QString>("result");
    const auto row = [](const char *name, const char *text, const char *result) {
        QTest::newRow(name) << QString::fromUtf8(text) << QString::fromUtf8(result);
    };
    row("a drive", R"(Session on C:\src\work\app: tests pass)", "Session on app: tests pass");
    row("with slashes", "edits D:/code/tool/main.go, then builds", "edits main.go, then builds");
    row("in brackets", R"(moved (C:\a\b\c.txt) away)", "moved (c.txt) away");
    row("a share", R"(share \\host\share\docs\plan.md done.)", "share plan.md done.");
    row("Unix", "config in /home/someone/.config/app/settings.json.", "config in settings.json.");
    row("a slash at the end", "repo at /Users/someone/src/app/ is clean", "repo at app is clean");
    row("in quotes", R"("C:\x\y" and 'E:\p\q')", R"("y" and 'q')");
    row("two", R"(two: C:\a\one C:\b\two)", "two: one two");
    row("a whole drive", R"(root C:\ only)", "root  only");
    row("a URL stays", "see https://example.com/a/b for docs",
        "see https://example.com/a/b for docs");
    row("and/or stays", "and/or M1/M2 done", "and/or M1/M2 done");
    row("a command stays", "ran /some-command", "ran /some-command");
    row("home stays", "~/.app/config.json updated", "~/.app/config.json updated");
    row("relative stays", R"(src\app\main.go relative)", R"(src\app\main.go relative)");
    row("none", "no paths here", "no paths here");
    row("empty", "", "");
}

void SessionTextTest::takesLocalPathsOut()
{
    QFETCH(QString, text);
    QFETCH(QString, result);
    QCOMPARE(withoutLocalPaths(text), result);
}

void SessionTextTest::makesTitles_data()
{
    QTest::addColumn<QString>("prompt");
    QTest::addColumn<QString>("title");
    const auto row = [](const char *name, const char *prompt, const char *title) {
        QTest::newRow(name) << QString::fromUtf8(prompt) << QString::fromUtf8(title);
    };
    row("plain", "fix the login bug\nmore detail", "fix the login bug");
    row("blank lines first", "\n  \n  hello  \n", "hello");
    row("pasted", "<pasted_content id=\"c4\">\nDeploy the shop\nsecond\n</pasted_content>",
        "Deploy the shop");
    row("pasted on one line", "<pasted_content id=\"c4\">Deploy the shop</pasted_content>",
        "Deploy the shop");
    row("a command",
        "<command-name>/clear</command-name>\n<command-message>clear</command-message>\n"
        "<command-args></command-args>",
        "/clear");
    row("without the caveat",
        "<local-command-caveat>Caveat: the messages\nbelow</local-command-caveat>\nreal prompt",
        "real prompt");
    row("without a reminder", "<system-reminder>\ncontext\n</system-reminder>\nwhat I asked",
        "what I asked");
    row("without output", "<local-command-stdout>a\nb</local-command-stdout>next", "next");
    row("one that does not end", "<system-reminder>\nwhat I asked", "what I asked");
    row("one that ends as another", "<system-reminder>a</local-command-stdout>\nb", "a");
    row("two of them",
        "<system-reminder>a</system-reminder ><system-reminder x=\"1\">b"
        "</system-reminder>c",
        "c");
    row("a local path", R"(look at C:\Users\me\shop\cart.cpp please)", "look at cart.cpp please");
    row("a Unix path", "look at /home/me/shop/cart.cpp please", "look at cart.cpp please");
    row("a route", "GET /api/users fails", "GET /api/users fails");
    row("a page", "see https://example.com/home/me", "see https://example.com/home/me");
    row("HTML stays", "why does <div> collapse?", "why does <div> collapse?");
    row("a password", "log in with PASSWORD=hunter2hunter2 please",
        "log in with PASSWORD=[secret] please");
    row("only tags", "<pasted_content id=\"c1\">\n</pasted_content>", "");
    row("empty", "  \n ", "");
}

void SessionTextTest::makesTitles()
{
    QFETCH(QString, prompt);
    QFETCH(QString, title);
    QCOMPARE(promptTitle(prompt), title);
}

void SessionTextTest::aTitleGivesItself()
{
    const QString title = promptTitle(QStringLiteral("word ").repeated(50));
    QCOMPARE(title.size(), kMaxTitle);
    QVERIFY(title.endsWith(u'…'));
    for (const QString &text : {title, QStringLiteral("a <div> b"), u"use [secret] now"_s,
                                u"with TOKEN=[secret] and Bearer [secret]"_s})
        QCOMPARE(promptTitle(text), text);
}

// A regular expression with the name of the end in it took hours for these.
void SessionTextTest::longPromptsAreQuick()
{
#ifdef HIGHRAVEN_SANITIZED
    constexpr qsizetype times = 20'000;
#else
    constexpr qsizetype times = 200'000;
#endif
    QElapsedTimer time;
    time.start();
    const QString start = u"<system-reminder>"_s;
    QCOMPARE(promptTitle(start.repeated(2 * times) + u"\nhello"_s), u"hello"_s);
    QCOMPARE(promptTitle((start + u"</system-reminder"_s).repeated(times)).isEmpty(), false);
    QCOMPARE(promptTitle((start + u"</system-reminder>"_s).repeated(times) + u"hello"_s),
             u"hello"_s);
    QVERIFY2(time.elapsed() < 20'000, qPrintable(QString::number(time.elapsed())));
}

void SessionTextTest::hidesSecrets_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<QString>("result");
    const auto hidden = [](const char *name, const QString &secret) {
        QTest::newRow(name) << u"use "_s + secret + u", then go"_s << u"use [secret], then go"_s;
    };
    const QString filler = u"abcdefghijklmnopqrstuvwxyz0123456789ABCD"_s;
    hidden("Anthropic", u"sk-ant-api03-"_s + filler);
    hidden("GitHub", u"gho_"_s + filler.first(36));
    hidden("GitHub, fine-grained", u"github_pat_"_s + filler);
    hidden("GitLab", u"glpat-"_s + filler.first(20));
    hidden("Slack", u"xoxb-"_s + filler.first(20));
    hidden("AWS", u"AKIA"_s + u"ABCDEFGH01234567"_s);
    hidden("Stripe", u"sk_"_s + u"live_"_s + filler.first(24));
    hidden("Hugging Face", u"hf_"_s + filler.first(34));
    hidden("Google, of a client", u"GOCSPX-"_s + filler.first(28));
    hidden("SendGrid", u"SG."_s + filler.first(22) + u'.' + filler);
    hidden("a JWT", u"eyJ"_s + filler + u".eyJ"_s + filler + u'.' + filler);
    hidden("a private key",
           u"-----BEGIN RSA PRIVATE KEY-----\nabc\n-----END RSA PRIVATE KEY-----"_s);
    const auto stays = [](const char *text) { QTest::newRow(text) << text << text; };
    QTest::newRow("a password in a URL") << "clone https://me:pass@git.example/shop"
                                         << "clone https://[secret]@git.example/shop";
    const auto named = [](const char *text, const char *result) {
        QTest::newRow(text) << text << result;
    };
    named("run with API_KEY=abc/def+0123 now", "run with API_KEY=[secret] now");
    named("--password='hunter2hunter2' fails", "--password='[secret]' fails");
    named("open https://shop.example/a?token=abcd1234&page=2",
          "open https://shop.example/a?token=[secret]&page=2");
    named("use redis://:hunter2hunter2@db:6379/0", "use redis://[secret]@db:6379/0");
    named("PASSWORD=Ab$cdefgh1234567 is wrong", "PASSWORD=[secret] is wrong");
    named("PASSWORD=abcdefgh$MORE(of)it, or not", "PASSWORD=[secret], or not");
    named("PASSWORD=longenough(99 fails", "PASSWORD=[secret] fails");
    named("PASSWORD=\"four words, one secret\" fails", "PASSWORD=\"[secret]\" fails");
    named("PASSWORD=\"a \\\"quoted\\\" one\" fails", "PASSWORD=\"[secret]\" fails");
    named("PASSWORD='never closed", "PASSWORD='never closed"); // no word of it is long enough
    named("PASSWORD=\"neverclosed", "PASSWORD=\"[secret]");
    named("PASSWORD=passw0r! fails", "PASSWORD=[secret] fails");
    named("(TOKEN=abcd1234)", "(TOKEN=[secret])");
    named("curl -H 'Authorization: Bearer abcdefgh12345678'",
          "curl -H 'Authorization: Bearer [secret]'");
    stays("why does token=readToken(file) fail?");
    stays("PASSWORD=$DB_PASSWORD and token=<your token>");
    stays("PASSWORD=\"${DB_PASSWORD}\" and token=$(cat token.txt)");
    stays("TOKEN=[secret] and TOKEN=\"[secret]\", as it was");
    stays("token=tokens[index] is empty");
    stays("max_tokens=100000000 is too much");
    stays("add bearer authentication-scheme to the API");
    stays("fix the password: reset does nothing");
    stays("see https://example.com:8443/a@b");
    stays("commit 0123456789abcdef0123456789abcdef01234567");
    stays("the task-sk-list and risk-based-approach-to-everything-we-do");
    stays("ghp_ is how they begin");
}

void SessionTextTest::hidesSecrets()
{
    QFETCH(QString, text);
    QTEST(withoutSecrets(text), "result");
}

// Each kind of text that a session sends, made from the agent's own input.
void SessionTextTest::noTextLeavesWithASecret()
{
    const QString key = u"sk-ant-api03-"_s + u"abcdefghijklmnopqrstuvwxyz0123456789"_s;
    const QString said = u"Use "_s + key + u" for it?"_s;
    const QString clean = u"Use [secret] for it?"_s;

    QCOMPARE(promptTitle(said), clean);
    QCOMPARE(replyQuestion(u"Done.\n"_s + said), clean);
    QCOMPARE(optionNames(QJsonArray{said, QJsonObject{{"label"_L1, said}}}),
             QStringList({clean, clean}));

    const QJsonObject asked{{"questions"_L1, QJsonArray{QJsonObject{{"question"_L1, said}}}}};
    QCOMPARE(askedQuestion(claudeCall(u"AskUserQuestion"_s, asked, {})), clean);
    QCOMPARE(codexQuestion(ToolCall{.tool = {}, .input = asked}), clean);
    QCOMPARE(antigravityQuestion(ToolCall{.tool = {}, .input = asked}), clean);

    const QJsonObject step{{"content"_L1, said}, {"status"_L1, "pending"_L1}};
    const ToolCall plan =
        claudeCall(u"mcp__ccd_turn__update_plan"_s, {{"items"_L1, QJsonArray{step}}}, {});
    QVERIFY(plan.tasks && plan.tasks->all);
    QCOMPARE(plan.tasks->all->value(0).text, clean);

    // One with a "/" is no path.
    QCOMPARE(lineToSend(u"set SECRET=/home/abc/def0123456 first"_s),
             u"set SECRET=[secret] first"_s);
}

void SessionTextTest::findsWhatIsAsked_data()
{
    QTest::addColumn<QString>("tool");
    QTest::addColumn<QJsonObject>("input");
    QTest::addColumn<QString>("question");
    const QString wrapUp = QStringLiteral("mcp__ccd_turn__wrap_up");
    const QString ask = QStringLiteral("AskUserQuestion");
    QTest::newRow("the end of a turn")
        << wrapUp << QJsonObject{{"recap", "done"}, {"ask", "Merge it\nnow?"}} << "Merge it now?";
    QTest::newRow("an end without one") << wrapUp << QJsonObject{{"recap", "done"}} << "";
    QTest::newRow("the first of two")
        << ask
        << QJsonObject{{"questions", QJsonArray{QJsonObject{{"question", "Which channel?"}},
                                                QJsonObject{{"question", "Second?"}}}}}
        << "Which channel?";
    QTest::newRow("no questions") << ask << QJsonObject{{"questions", QJsonArray()}} << "";
    QTest::newRow("a local path") << wrapUp
                                  << QJsonObject{{"ask", R"(Delete C:\Users\me\shop\out.txt?)"}}
                                  << "Delete out.txt?";
    QTest::newRow("another tool") << QStringLiteral("Bash") << QJsonObject{{"ask", "no?"}} << "";
    QTest::newRow("no input") << wrapUp << QJsonObject() << "";
}

void SessionTextTest::findsWhatIsAsked()
{
    QFETCH(QString, tool);
    QFETCH(QJsonObject, input);
    QFETCH(QString, question);
    QCOMPARE(askedQuestion(claudeCall(tool, input, {})), question);
}

void SessionTextTest::findsTheQuestionOfAReply_data()
{
    QTest::addColumn<QString>("reply");
    QTest::addColumn<QString>("question");
    const auto row = [](const char *name, const char *reply, const char *question) {
        QTest::newRow(name) << QString::fromUtf8(reply) << QString::fromUtf8(question);
    };
    row("last line", "Done.\n\nShould I merge and push it?", "Should I merge and push it?");
    row("last sentence", "Both pass. Should I merge it, or not yet?\n",
        "Should I merge it, or not yet?");
    row("after a shout", "All green! Ship it?", "Ship it?");
    row("bold", "**Should I start on M3?**", "Should I start on M3?");
    row("a list's item", "- Want me to fix it now?", "Want me to fix it now?");
    row("closing quotes", "Is it \xe2\x80\x9cready?\xe2\x80\x9d", "Is it \xe2\x80\x9cready?");
    row("a statement", "Merged and pushed.", "");
    row("answered at once", "Is it there?\n\nIt is: the test passed.", "");
    row("code", "Run this:\n```\nls -la?\n```", "");
    row("empty", "", "");
    row("only marks", "\n***\n", "");
    row("the last of three", "I wondered why? It turned out fine. Which one first, A or B?\n\n ",
        "Which one first, A or B?");
    row("Windows line ends", "Done.\r\nMerge it?\r\n", "Merge it?");
    row("a local path", "Delete /home/me/shop/out.txt?", "Delete out.txt?");
}

void SessionTextTest::findsTheQuestionOfAReply()
{
    QFETCH(QString, reply);
    QFETCH(QString, question);
    QCOMPARE(replyQuestion(reply), question);
}

void SessionTextTest::splitsCommands_data()
{
    QTest::addColumn<QString>("command");
    QTest::addColumn<QList<QStringList>>("parts");
    using Parts = QList<QStringList>;
    QTest::newRow("empty") << "" << Parts{};
    QTest::newRow("one") << "git  status\t-s" << Parts{{"git", "status", "-s"}};
    QTest::newRow("joined") << "a && b||c;d | e\nf & g\r\nh"
                            << Parts{{"a"}, {"b"}, {"c"}, {"d"}, {"e"}, {"f"}, {"g"}, {"h"}};
    QTest::newRow("quotes") << R"(cd "my shop" 'a;b' x"y z"w)"
                            << Parts{{"cd", "my shop", "a;b", "xy zw"}};
    QTest::newRow("an empty word") << R"(a "" b)" << Parts{{"a", "", "b"}};
    QTest::newRow("backslashes") << R"(cd C:\src\shop)" << Parts{{"cd", R"(C:\src\shop)"}};
    QTest::newRow("a quote that never ends") << "a 'b && c" << Parts{{"a", "b && c"}};
}

void SessionTextTest::splitsCommands()
{
    QFETCH(QString, command);
    QFETCH(QList<QStringList>, parts);
    QCOMPARE(splitCommand(command), parts);
}

void SessionTextTest::fillsInVariables_data()
{
    QTest::addColumn<QString>("command");
    QTest::addColumn<QString>("last"); // the last word, filled in
    const auto row = [](const char *name, const QString &command, const QString &last) {
        QTest::newRow(name) << command << last;
    };
    row("plain", "R=/shop; cd $R", "/shop");
    row("braces and quotes", R"(R="/my shop"; cd "${R}/sub")", "/my shop/sub");
    row("one from another", "R=/shop; W=$R/tree; cd $W", "/shop/tree");
    row("the longest name", "R=/shop; cd $RX", "$RX");
    row("exported", "export R=/shop && cd $R", "/shop");
    row("declared", "declare -r R=/shop; cd $R", "/shop");
    row("set again", "R=/shop; R=/other; cd $R", "/other");
    row("home", "cd $HOME", QDir::homePath());
    row("not set", "cd $R", "$R");
    row("only for a command", "R=/shop git status; cd $R", "$R");
    row("from a command", "R=$(mktemp -d); cd $R", "$R");
    row("from a command, in quotes", R"-(R="$(mktemp -d)"; cd $R)-", "$R");
    row("from a command, in backquotes", "R=`mktemp -d`; cd $R", "$R");
    row("no longer known", "R=/shop; R=$(mktemp -d); cd $R", "$R");
    row("added to", "R=/shop; R+=/sub; cd $R", "$R");
    row("in a loop", "R=/shop; for R in /a /b; do cd $R", "$R");
    row("in a condition", "R=/shop; if true; then R=/a; fi; cd $R", "$R");
    row("later in a condition", "if true; then\necho\nR=/a\nfi\ncd $R", "$R");
    row("after a condition", "if true; then echo; fi; R=/shop; cd $R", "/shop");
    row("another expansion", "R=/shop; cd ${R%/*}", "${R%/*}");
}

void SessionTextTest::fillsInVariables()
{
    QFETCH(QString, command);
    QFETCH(QString, last);
    ShellVariables variables;
    const QList<QStringList> commands = splitCommand(command);
    for (const QStringList &words : commands)
        variables.read(words);
    QCOMPARE(variables.expanded(commands.last().last()), last);
}

void SessionTextTest::readsCommandNames()
{
    QCOMPARE(commandName(QStringLiteral("git")), QStringLiteral("git"));
    QCOMPARE(commandName(QStringLiteral("({Git.EXE")), QStringLiteral("git"));
    QCOMPARE(commandName(QStringLiteral("(")), QString());
}

QTEST_GUILESS_MAIN(SessionTextTest)
#include "tst_sessiontext.moc"
