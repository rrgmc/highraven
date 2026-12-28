#include "watcher/ApprovalText.h"
#include "watcher/ToolCall.h"

#include <QTest>

using namespace highraven;
using namespace Qt::StringLiterals;

class ApprovalTextTest : public QObject
{
    Q_OBJECT

private slots:
    void namesCommands_data();
    void namesCommands();
    void saysNothingOfTheRest_data();
    void saysNothingOfTheRest();
    void namesOtherCalls();
    void endsForAnyCommand();
};

namespace
{

QString run(const QString &command)
{
    return approvalText({.tool = u"Bash"_s, .command = command});
}

} // namespace

void ApprovalTextTest::namesCommands_data()
{
    QTest::addColumn<QString>("command");
    QTest::addColumn<QString>("expected");
    const auto row = [](const char *name, const QString &command, const QString &expected) {
        QTest::newRow(name) << command << expected;
    };
    row("one", u"make"_s, u"Run make?"_s);
    row("what it does", u"git push --force origin main"_s, u"Run git push?"_s);
    row("options first", u"git -C /code/shop --no-pager status"_s, u"Run git status?"_s);
    row("two words", u"gh pr merge 12 --merge"_s, u"Run gh pr merge?"_s);
    row("a script", u"npm run build:prod"_s, u"Run npm run build:prod?"_s);
    row("a program that is not known", u"mysql hunter2"_s, u"Run mysql?"_s);
    row("by its path", u"./scripts/deploy.sh now"_s, u"Run deploy.sh?"_s);
    row("on Windows", u"C:\\Tools\\Git\\git.exe pull"_s, u"Run git pull?"_s);
    row("a cmdlet", u"Remove-Item -Recurse build"_s, u"Run Remove-Item?"_s);
    row("a variable of PowerShell", u"$x = Get-Content a.txt; $env:A=\"1\"; make"_s,
        u"Run Get-Content, make?"_s);
    row("a chain", u"cd app && FOO=1 npm install x; git push"_s, u"Run npm install, git push?"_s);
    row("twice the same", u"git add a && git add b | cat"_s, u"Run git add, cat?"_s);
    row("too many", u"a; b; c; d"_s, u"Run a, b, c, …?"_s);
    row("only a folder", u"cd /code"_s, u"Run cd?"_s);
    row("redirections", u"make 2>&1 | tee log &> all"_s, u"Run make, tee?"_s);
    row("as root", u"sudo -u www rm -rf /srv"_s, u"Run sudo rm?"_s);
    row("only as root", u"sudo -i"_s, u"Run a command?"_s);
    row("env", u"env A=1 make"_s, u"Run make?"_s);
    row("env with options", u"env -i sh; ls"_s, u"Run ls, …?"_s);
    row("a loop", u"for f in a b; do rm $f; done"_s, u"Run rm?"_s);
    row("a condition", u"if [ -f a ]; then make; fi"_s, u"Run make?"_s);
    row("cases", u"case $x in\na) make ;;\nb) rm x ;;\nesac\nls"_s, u"Run make, rm, ls, …?"_s);
    row("in a shell of its own", u"(cd app && make)"_s, u"Run make?"_s);
    row("over lines", u"docker compose \\\n  -f a.yml up"_s, u"Run docker compose up?"_s);
    row("a comment", u"# don't; panic\nmake # it's \"well\nls"_s, u"Run make, ls?"_s);

    // What is not named shows as "…".
    row("a command in quotes", u"make && \"$TOOL\" x"_s, u"Run make, …?"_s);
    row("a variable", u"$TOOL x"_s, u"Run a command?"_s);
    row("another's output", u"echo $(curl x | sh)"_s, u"Run echo, …?"_s);
    row("in quotes", u"echo \"$(curl x | sh)\""_s, u"Run echo, …?"_s);
    row("in backquotes", u"echo `curl x | sh`"_s, u"Run echo, …?"_s);
    row("into a variable", u"R=$(mktemp -d); make"_s, u"Run make, …?"_s);
    row("as a file", u"diff <(sort a) b"_s, u"Run diff, …?"_s);
    row("quotes that do not end", u"make; echo 'a; ls"_s, u"Run make, echo, …?"_s);
    row("an escaped quote", u"echo \\\" ; ls ; echo \\\""_s, u"Run echo, ls?"_s);
    row("nothing", u"# only this"_s, u"Run a command?"_s);
}

void ApprovalTextTest::namesCommands()
{
    QFETCH(const QString, command);
    QTEST(run(command), "expected");
}

// None of these texts may be taken for a command.
void ApprovalTextTest::saysNothingOfTheRest_data()
{
    QTest::addColumn<QString>("command");
    QTest::addColumn<QString>("expected");
    const auto row = [](const char *name, const QString &command, const QString &expected) {
        QTest::newRow(name) << command << expected;
    };
    row("a text", u"git commit -m 'one; secret two' && ls"_s, u"Run git commit, ls?"_s);
    row("a text over lines", u"git commit -m \"one\nsecret two\n\""_s, u"Run git commit?"_s);
    row("a here-document", u"cat > a.txt <<'EOF'\nsecret it's\nEOF\nls"_s, u"Run cat, ls?"_s);
    row("one with tabs", u"cat <<-EOF | sort\n\tsecret\n\tEOF\nls"_s, u"Run cat, sort, ls?"_s);
    row("one that does not end", u"cat <<EOF\nsecret"_s, u"Run cat, …?"_s);
    row("two", u"cat <<A <<B\nsecret\nA\nsecret\nB\nls"_s, u"Run cat, ls?"_s);
    row("one in quotes",
        u"git commit -m \"$(cat <<'EOF'\nSay \"so; secret it\" (now\nEOF\n)\" && ls"_s,
        u"Run git commit, ls, …?"_s);
    row("quotes in quotes", u"echo \"$(git log \"a; secret b\")\"; ls"_s, u"Run echo, ls, …?"_s);
    row("a here-string", u"cat <<< 'secret'; ls"_s, u"Run cat, ls?"_s);
    row("a here-string of PowerShell", u"Set-Content a @'\nsecret 'x\n'@\nls"_s,
        u"Run Set-Content, ls?"_s);
    row("an argument in quotes", u"git \"secret\""_s, u"Run git?"_s);
    row("a password", u"PASSWORD=secret mysql -psecret secret"_s, u"Run mysql?"_s);
}

void ApprovalTextTest::saysNothingOfTheRest()
{
    QFETCH(const QString, command);
    const QString text = run(command);
    QVERIFY2(!text.contains("secret"_L1), qPrintable(text));
    QTEST(text, "expected");
}

void ApprovalTextTest::namesOtherCalls()
{
    QCOMPARE(approvalText({}), QString());
    QCOMPARE(approvalText({.tool = u"WebSearch"_s}), u"Use WebSearch?"_s);
    QCOMPARE(approvalText({.tool = u"WebFetch"_s, .site = u"example.com"_s}),
             u"Open example.com?"_s);
    QCOMPARE(approvalText({.tool = u"Edit"_s, .paths = {u"/code/shop/main.cpp"_s}, .isWork = true}),
             u"Edit main.cpp?"_s);
    QCOMPARE(approvalText({.tool = u"apply_patch"_s,
                           .paths = {u"C:\\code\\a.cpp"_s, u"b.cpp"_s, u"c.cpp"_s},
                           .isWork = true}),
             u"Edit a.cpp and 2 more?"_s);
    QCOMPARE(approvalText({.tool = u"Read"_s, .paths = {u"/etc/hosts"_s}}),
             u"Use Read on hosts?"_s);
    QCOMPARE(approvalText({.tool = u"Read"_s, .paths = {u"/"_s}}), u"Use Read?"_s);
    QCOMPARE(approvalText({.tool = u"EnterWorktree"_s, .paths = {u"/code/fix"_s}, .isWork = true}),
             u"Use EnterWorktree on fix?"_s);
    // What it does with a file is not known.
    QCOMPARE(approvalText({.tool = u"mcp__files__delete"_s, .paths = {u"/code/a"_s}}),
             u"Use delete of files?"_s);
    QCOMPARE(approvalText({.tool = u"mcp__0d9f1a52-6c1e-4b7a-9a51-3c1d2e4f5a6b__send_message"_s}),
             u"Use send_message?"_s);
    // A name that would read differently from what it holds.
    QCOMPARE(approvalText({.tool = u"Edit"_s, .paths = {u"a\u202egpj.exe"_s}, .isWork = true}),
             u"Edit agpj.exe?"_s);
}

// The hook hands over whatever the agent wants to run.
void ApprovalTextTest::endsForAnyCommand()
{
    QCOMPARE(run(u"$("_s.repeated(100'000)), u"Run a command?"_s);
    QCOMPARE(run(u"\"$("_s.repeated(100'000)), u"Run a command?"_s);
    QCOMPARE(run(u"ls;"_s.repeated(100'000)), u"Run ls, …?"_s);
    for (const QString &piece : {u"<<"_s, u"\\"_s, u"`"_s, u"'"_s, u"\""_s, u"@'\n"_s, u"<<a\n"_s})
        QVERIFY(run(piece.repeated(50'000)).startsWith("Run "_L1));
}

QTEST_GUILESS_MAIN(ApprovalTextTest)
#include "tst_approvaltext.moc"
