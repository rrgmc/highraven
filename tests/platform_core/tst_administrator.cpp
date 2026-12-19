// Windows only, and as an ordinary user: what an administrator's command asks before it begins.
#include "platform/core/Administrator.h"
#include "platform/core/PrivateFiles.h"
#include "platform/core/ServiceControl.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using namespace highraven;
using namespace Qt::StringLiterals;

class AdministratorTest : public QObject
{
    Q_OBJECT

private slots:
    void cleanup() { keepFilesPrivateTo(QString()); }
    void knowsTheFolders();
    void makesFilesPrivateToAService();
    void distrustsAFolderThatWasThere();
    void findsNoUnknownService();
};

void AdministratorTest::knowsTheFolders()
{
    // Not what the environment says.
    const QByteArray before = qgetenv("ProgramData");
    qputenv("ProgramData", "C:\\elsewhere");
    const QString data = programDataFolder();
    qputenv("ProgramData", before);
    QVERIFY(QDir(data).exists());
    QVERIFY(!data.contains(u"elsewhere"_s));
    QVERIFY(QDir(programFilesFolder()).exists());
    QVERIFY(!programFilesFolder().contains(u'\\'));
}

void AdministratorTest::makesFilesPrivateToAService()
{
    const QTemporaryDir folder;
    const QString path = folder.filePath(u"data"_s);
    QVERIFY(ensurePrivateFolder(path));
    QVERIFY(isPrivate(path));

    keepFilesPrivateTo(serviceAccountSid(u"HighRavenCollector"_s));
    QVERIFY(!isPrivate(path)); // the user is another one for the service
    QString error;
    QVERIFY2(makePrivate(path, &error), qPrintable(error));
    QVERIFY(isPrivate(path));

    keepFilesPrivateTo(QString());
    QVERIFY(!isPrivate(path));
    QVERIFY2(makePrivate(path, &error), qPrintable(error)); // or it could not be deleted
}

void AdministratorTest::distrustsAFolderThatWasThere()
{
    const QTemporaryDir folder;
    const QString sid = serviceAccountSid(u"HighRavenCollector"_s);
    const QString path = folder.filePath(u"High Raven"_s);
    QString error;
    QVERIFY2(isSafeForService(path, sid, &error), qPrintable(error)); // nobody made it yet
    QVERIFY(QDir().mkpath(path));
    QVERIFY(QFile::setPermissions(path, QFile::permissions(path) | QFile::WriteOther));
    QVERIFY(!isSafeForService(path, sid, &error));
    QVERIFY2(error.contains(u"High Raven"_s), qPrintable(error));

    const QString file = folder.filePath(u"file"_s);
    QVERIFY(QFile(file).open(QIODevice::WriteOnly));
    QVERIFY(!isSafeForService(file, sid, &error));
}

void AdministratorTest::findsNoUnknownService()
{
    QString error = u"before"_s;
    QVERIFY(!systemServices()->find(u"HighRavenCollector-unknown"_s, &error));
    QCOMPARE(error, QString());
    // One that is on every Windows.
    const auto known = systemServices()->find(u"EventLog"_s, &error);
    QVERIFY2(known.has_value(), qPrintable(error));
    QCOMPARE(known->state, ServiceInfo::State::Running);
    QVERIFY(!known->command.isEmpty());
}

QTEST_GUILESS_MAIN(AdministratorTest)
#include "tst_administrator.moc"
