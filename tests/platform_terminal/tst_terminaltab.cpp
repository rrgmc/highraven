// Which tab has a session's terminal, by its title.
#include "platform/terminal/TerminalTab.h"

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
};

QTEST_GUILESS_MAIN(TerminalTabTest)
#include "tst_terminaltab.moc"
