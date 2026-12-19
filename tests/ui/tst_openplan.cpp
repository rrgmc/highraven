// Which link of a session this computer opens.
#include "protocol/Session.h"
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
        const OpenPlan plan = OpenPlan::of(session, machine, [hasApp](const QString &scheme) {
            return hasApp && scheme == u"claude";
        });
        QTEST(plan.link, "link");
        QTEST(plan.page, "page");
    }
};

QTEST_GUILESS_MAIN(OpenPlanTest)
#include "tst_openplan.moc"
