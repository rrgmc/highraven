// Titles, questions and other texts that leave the machine.
#include "reporter/ClaudeTools.h"
#include "reporter/Questions.h"
#include "reporter/ShellCommand.h"
#include "reporter/Text.h"

#include <QJsonArray>
#include <QTest>

using namespace highraven;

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
    void findsWhatIsAsked_data();
    void findsWhatIsAsked();
    void findsTheQuestionOfAReply_data();
    void findsTheQuestionOfAReply();
    void splitsCommands_data();
    void splitsCommands();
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
    row("HTML stays", "why does <div> collapse?", "why does <div> collapse?");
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
    for (const QString &text : {title, QStringLiteral("a <div> b")})
        QCOMPARE(promptTitle(text), text);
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

void SessionTextTest::readsCommandNames()
{
    QCOMPARE(commandName(QStringLiteral("git")), QStringLiteral("git"));
    QCOMPARE(commandName(QStringLiteral("({Git.EXE")), QStringLiteral("git"));
    QCOMPARE(commandName(QStringLiteral("(")), QString());
}

QTEST_GUILESS_MAIN(SessionTextTest)
#include "tst_sessiontext.moc"
