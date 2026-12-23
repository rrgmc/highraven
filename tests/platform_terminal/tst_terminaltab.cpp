// Which tab has a session's terminal, by its title.
#include "platform/terminal/TerminalTab.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using namespace highraven;
using namespace Qt::StringLiterals;

class TerminalTabTest : public QObject
{
    Q_OBJECT

private slots:
    void findsIt_data()
    {
        QTest::addColumn<QString>("title");
        QTest::addColumn<QStringList>("others");
        QTest::addColumn<QStringList>("tabs");
        QTest::addColumn<int>("tab"); // -1: not sure
        const QString fix = u"✳ Fix the login"_s;
        QTest::newRow("its own title")
            << fix << QStringList{u"pwsh"_s} << QStringList{u"pwsh"_s, fix} << 1;
        QTest::newRow("the sign in front has changed")
            << u"⠂ Fix the login"_s << QStringList{u"pwsh"_s}
            << QStringList{u"⠐ Fix the login"_s, u"pwsh"_s} << 0;
        QTest::newRow("a part of another") << u"Fix"_s << QStringList{u"Fix the login"_s}
                                           << QStringList{u"Fix the login"_s, u"Fix"_s} << 1;
        QTest::newRow("two of the same") << fix << QStringList{fix} << QStringList{fix, fix} << -1;
        QTest::newRow("two, with other signs")
            << u"⠂ Claude Code"_s << QStringList{u"✳ Claude Code"_s}
            << QStringList{u"⠂ Claude Code"_s, u"✳ Claude Code"_s} << -1;
        // The session's own tab may be the one with the other name.
        QTest::newRow("two, one of them renamed")
            << fix << QStringList{fix} << QStringList{u"mine"_s, fix} << -1;
        QTest::newRow("renamed, or another pane is in use")
            << fix << QStringList{u"pwsh"_s} << QStringList{u"mine"_s, u"pwsh"_s} << -1;
        QTest::newRow("another tab was given its title")
            << fix << QStringList{u"pwsh"_s} << QStringList{fix, fix} << -1;
        QTest::newRow("only a sign")
            << u"~"_s << QStringList{u"/"_s} << QStringList{u"/"_s, u"~"_s} << 1;
        QTest::newRow("no title") << u" "_s << QStringList{u"pwsh"_s}
                                  << QStringList{u""_s, u"pwsh"_s} << -1;
        QTest::newRow("no tabs") << fix << QStringList() << QStringList() << -1;
    }

    void findsIt()
    {
        QFETCH(QString, title);
        QFETCH(QStringList, others);
        QFETCH(QStringList, tabs);
        QTEST(int(tabOfTitle(title, others, tabs).value_or(-1)), "tab");
    }

    // Two sessions that had titles of their own once: both are found when these are the same, also
    // the one that nobody asked for.
    void remembersIt()
    {
        TabMemory memory;
        const TitledConsole one{u"c1"_s, u"✳ Fix the login"_s};
        const TitledConsole two{u"c2"_s, u"✳ Tides"_s};
        const QList<NamedTab> tabs{{u"t1"_s, u"✳ Tides"_s}, {u"t2"_s, u"✳ Fix the login"_s}};
        QCOMPARE(find(one, QList{two}, tabs, memory), 1);
        const TitledConsole sameOne{u"c1"_s, u"✳ Claude Code"_s};
        const TitledConsole sameTwo{u"c2"_s, u"✳ Claude Code"_s};
        // Another tab came before them, and one of them has a name of its own.
        const QList<NamedTab> later{
            {u"t3"_s, u"pwsh"_s}, {u"t1"_s, u"✳ Claude Code"_s}, {u"t2"_s, u"mine"_s}};
        const QList<TitledConsole> beside{sameTwo, {u"c3"_s, u"pwsh"_s}};
        QCOMPARE(find(sameOne, beside, later, memory), 2);
        QCOMPARE(find(sameTwo, QList{sameOne}, later, memory), 1);
        // The titles of the others cannot be read.
        QCOMPARE(find(sameOne, std::nullopt, later, memory), 2);
        // Its tab is gone, as when it was moved to another window.
        QCOMPARE(find(sameOne, beside, {later.at(0), later.at(1)}, memory), -1);
        // One that was never told.
        QCOMPARE(find({u"c9"_s, u"✳ Claude Code"_s}, beside, later, memory), -1);
    }

    // What the titles say now counts more.
    void theTitleFirst()
    {
        TabMemory memory;
        memory.remember(u"c1"_s, u"t1"_s);
        const QList<NamedTab> tabs{{u"t1"_s, u"pwsh"_s}, {u"t2"_s, u"Tides"_s}};
        QCOMPARE(find({u"c1"_s, u"Tides"_s}, QList<TitledConsole>(), tabs, memory), 1);
        QCOMPARE(memory.tabOf(u"c1"_s), u"t2"_s);
    }

    void withoutIds()
    {
        TabMemory memory;
        const QList<NamedTab> tabs{{QString(), u"Tides"_s}, {QString(), u"pwsh"_s}};
        QCOMPARE(find({QString(), u"Tides"_s}, QList<TitledConsole>(), tabs, memory), 0);
        QCOMPARE(find({QString(), u"other"_s}, QList<TitledConsole>(), tabs, memory), -1);
    }

    void keepsThem()
    {
        const QTemporaryDir folder;
        const QString file = folder.filePath(u"cache/terminal-tabs.json"_s);
        QVERIFY(TabMemory().save(file));
        QVERIFY(!QFile::exists(file)); // nothing to keep
        TabMemory memory = TabMemory::load(file);
        for (int i = 0; i < 150; ++i)
            memory.remember(u"c%1"_s.arg(i), u"t%1"_s.arg(i));
        QVERIFY(memory.save(file));
        const TabMemory again = TabMemory::load(file);
        QCOMPARE(again.tabOf(u"c149"_s), u"t149"_s);
        QCOMPARE(again.tabOf(u"c0"_s), QString()); // the oldest go
        QFile broken(file);
        QVERIFY(broken.open(QIODevice::WriteOnly));
        broken.write("[{\"console\": 5}, 7");
        broken.close();
        QCOMPARE(TabMemory::load(file).tabOf(u"c149"_s), QString());
    }

private:
    static int find(const TitledConsole &console, const std::optional<QList<TitledConsole>> &others,
                    const QList<NamedTab> &tabs, TabMemory &memory)
    {
        return int(findTab(console, others, tabs, memory).value_or(-1));
    }
};

QTEST_GUILESS_MAIN(TerminalTabTest)
#include "tst_terminaltab.moc"
