// What we tell Windows about a service, worked out without Windows.
#include "platform/core/ServiceControl.h"

#include <QTest>

using namespace highraven;
using namespace Qt::StringLiterals;

class ServiceControlTest : public QObject
{
    Q_OBJECT

private slots:
    void quotesTheProgram();
    void quotesWhatNeedsIt();
    void knowsTheAccount();
};

void ServiceControlTest::quotesTheProgram()
{
    const QString inProgramFiles =
        uR"("C:\Program Files\High Raven Collector\highraven-collector.exe" service run)"_s;
    QCOMPARE(serviceCommand(u"C:/Program Files/High Raven Collector/highraven-collector.exe"_s,
                            {u"service"_s, u"run"_s}),
             inProgramFiles);
    // Also where nothing asks for it.
    const QString plain = uR"("C:\hr\collector.exe")"_s;
    QCOMPARE(serviceCommand(u"C:/hr/collector.exe"_s, {}), plain);
}

void ServiceControlTest::quotesWhatNeedsIt()
{
    const QString folder = uR"("C:\c.exe" --data "C:/some data/x" run)"_s;
    QCOMPARE(serviceCommand(u"C:/c.exe"_s, {u"--data"_s, u"C:/some data/x"_s, u"run"_s}), folder);
    const QString backslash = uR"(C:\some data\)"_s;
    const QString doubled = uR"("C:\c.exe" "C:\some data\\")"_s;
    QCOMPARE(serviceCommand(u"C:/c.exe"_s, {backslash}), doubled);
}

void ServiceControlTest::knowsTheAccount()
{
    const QString account = uR"(NT SERVICE\HighRavenCollector)"_s;
    QCOMPARE(serviceAccount(u"HighRavenCollector"_s), account);
    // As "sc showsid" gives them.
    QCOMPARE(serviceAccountSid(u"HighRavenCollector"_s),
             u"S-1-5-80-3823977851-1620119747-2982202741-1195485286-454276514"_s);
    QCOMPARE(serviceAccountSid(u"TrustedInstaller"_s),
             u"S-1-5-80-956008885-3418522649-1831038044-1853292631-2271478464"_s);
}

QTEST_GUILESS_MAIN(ServiceControlTest)
#include "tst_servicecontrol.moc"
