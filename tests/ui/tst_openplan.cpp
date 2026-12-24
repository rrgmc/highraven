// Which link of a session this computer opens.
#include "protocol/Session.h"
#include "ui/data/LinkTemplates.h"
#include "ui/sessions/OpenPlan.h"

#include <QTest>

using namespace highraven;
using namespace Qt::StringLiterals;

namespace
{

const QString kWeb = u"https://claude.ai/code/session_01AB"_s;
const QString kApp = u"claude://claude.ai/code/session_01AB"_s;
const QString kLocal = u"claude://claude.ai/epitaxy/local_1a-2b"_s;

} // namespace

class OpenPlanTest : public QObject
{
    Q_OBJECT

private slots:
    void takesTheBest_data()
    {
        QTest::addColumn<OpenLinks>("open");
        QTest::addColumn<QString>("machine");
        QTest::addColumn<bool>("hasApp");
        QTest::addColumn<QString>("link");
        QTest::addColumn<QString>("page");
        const OpenLinks all{kWeb, kApp, kLocal};
        const OpenLinks remote{kWeb, kApp, {}};
        const OpenLinks local{{}, {}, kLocal};
        QTest::newRow("here") << all << "laptop" << true << kLocal << kWeb;
        QTest::newRow("here, without the app") << all << "laptop" << false << kWeb << "";
        QTest::newRow("elsewhere") << all << "desk" << true << kApp << kWeb;
        QTest::newRow("elsewhere, without the app") << all << "desk" << false << kWeb << "";
        QTest::newRow("a terminal's, here") << remote << "laptop" << true << kApp << kWeb;
        QTest::newRow("only local, here") << local << "laptop" << true << kLocal << "";
        QTest::newRow("only local, elsewhere") << local << "desk" << true << "" << "";
        QTest::newRow("only local, not known where") << local << "" << true << "" << "";
        QTest::newRow("only local, without the app") << local << "laptop" << false << "" << "";
        QTest::newRow("none") << OpenLinks() << "laptop" << true << "" << "";
    }

    void takesTheBest()
    {
        QFETCH(OpenLinks, open);
        QFETCH(QString, machine);
        QFETCH(bool, hasApp);
        Session session;
        session.machine = u"laptop"_s;
        session.open = open;
        const OpenPlan plan = OpenPlan::of(session, machine, {}, [hasApp](const QString &scheme) {
            return hasApp && scheme == u"claude";
        });
        QTEST(plan.link, "link");
        QTEST(plan.page, "page");
        QVERIFY(!plan.terminal);
    }

    void usesTheTemplateOfTheAccount_data()
    {
        QTest::addColumn<QString>("account");
        QTest::addColumn<QStringList>("programs");
        QTest::addColumn<QString>("link");
        QTest::addColumn<QString>("page");
        QTest::addColumn<QString>("plain");
        const QString wrapped = u"switcher://open/work/"_s + kLocal;
        const QStringList both{u"claude"_s, u"switcher"_s};
        QTest::newRow("its account") << "0a1b" << both << wrapped << kWeb << kLocal;
        QTest::newRow("only that program")
            << "0a1b" << QStringList{u"switcher"_s} << wrapped << kWeb << "";
        QTest::newRow("without that program")
            << "0a1b" << QStringList{u"claude"_s} << kLocal << kWeb << "";
        QTest::newRow("without any") << "0a1b" << QStringList() << kWeb << "" << "";
        QTest::newRow("another account") << "2c3d" << both << kLocal << kWeb << "";
        QTest::newRow("no account") << "" << both << kLocal << kWeb << "";
    }

    void usesTheTemplateOfTheAccount()
    {
        QFETCH(QString, account);
        QFETCH(QStringList, programs);
        LinkTemplates templates;
        templates.set(u"0a1b"_s, u"switcher://open/work/{link}"_s);
        Session session;
        session.machine = u"laptop"_s;
        session.accountId = account;
        session.open = {kWeb, kApp, kLocal};
        const auto hasProgram = [&programs](const QString &scheme) {
            return programs.contains(scheme);
        };
        const OpenPlan plan = OpenPlan::of(session, u"laptop"_s, templates, hasProgram);
        QTEST(plan.link, "link");
        QTEST(plan.page, "page");
        QTEST(plan.defaultLink, "plain");
        // A session that has only a page never goes to the program.
        session.open = {kWeb, {}, {}};
        QCOMPARE(OpenPlan::of(session, u"laptop"_s, templates, hasProgram).link, kWeb);
    }

    void showsTheTerminalOnlyHere()
    {
        Session session;
        session.machine = u"laptop"_s;
        session.state = SessionState::Working;
        session.open.terminal = true;
        const auto terminal = [&session](const QString &machine) {
            return OpenPlan::of(session, machine, {}, [](const QString &) { return true; })
                .terminal;
        };
        QVERIFY(terminal(u"laptop"_s));
        QVERIFY(!terminal(u"desk"_s));
        QVERIFY(!terminal({}));
        session.open.app = kApp; // with Remote Control as well
        QVERIFY(terminal(u"laptop"_s));
        session.state = SessionState::Ended;
        QVERIFY(!terminal(u"laptop"_s));
        // It goes between the computers as a word, with nothing of the process.
        QCOMPARE(OpenLinks::fromJson(session.open.toJson()), session.open);
        QCOMPARE(session.open.toJson().value(u"terminal"_s), QJsonValue(true));
    }
};

QTEST_GUILESS_MAIN(OpenPlanTest)
#include "tst_openplan.moc"
