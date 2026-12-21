// Setting up the Windows service, with a stand-in for Windows' list of services. The real one is
// tried by packaging/windows/check-service.ps1.
#include "collector/Collector.h"
#include "collector/CollectorMove.h"
#include "collector/ServiceInstall.h"
#include "platform/core/PrivateFiles.h"
#include "secure/TestTls.h"
#include "support/TestFolder.h"

#include <QDir>
#include <QFile>
#include <QTest>

#include <memory>

using namespace highraven;
using namespace Qt::StringLiterals;

namespace
{

// Keeps one service, and what was done to it.
class FakeServices : public ServiceControl
{
public:
    std::optional<ServiceInfo> service;
    QStringList log;
    QString refuses; // the step that fails

    std::optional<ServiceInfo> find(const QString &, QString *error) const override
    {
        error->clear();
        return service;
    }
    bool set(const ServiceDefinition &wanted, QString *error) override
    {
        if (!step(u"set"_s, error))
            return false;
        if (!service)
            service = ServiceInfo();
        service->command = wanted.command;
        return true;
    }
    bool start(const QString &, QString *error) override
    {
        if (!step(u"start"_s, error))
            return false;
        service->state = ServiceInfo::State::Running;
        return true;
    }
    bool stop(const QString &, QString *error) override
    {
        if (!step(u"stop"_s, error))
            return false;
        service->state = ServiceInfo::State::Stopped;
        return true;
    }
    bool remove(const QString &, QString *error) override
    {
        if (!step(u"remove"_s, error))
            return false;
        service.reset();
        return true;
    }

private:
    bool step(const QString &name, QString *error)
    {
        log.append(name);
        if (name != refuses)
            return true;
        *error = u"no "_s + name;
        return false;
    }
};

bool write(const QString &path, const QByteArray &text)
{
    QFile file(path);
    return QDir().mkpath(QFileInfo(path).path()) && file.open(QIODevice::WriteOnly) &&
           file.write(text) == text.size();
}

QByteArray read(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// A collector that has run in this folder, on a free port.
bool makeCollector(const AppPaths &paths)
{
    if (!write(paths.configFile(App::Collector), R"({"name": "Old", "port": 0})"))
        return false;
    return Collector(paths, {}).start() == InstanceLock::Result::Taken;
}

} // namespace

class ServiceInstallTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void namesTheService();
    void installs();
    void needsEveryFile();
    void doesNotInstallWhatDoesNotStart();
    void upgrades();
    void goesOnWhenAnUpgradeFails_data();
    void goesOnWhenAnUpgradeFails();
    void setsUpItselfAgain();
    void uninstalls();
    void movesACollector();
    void movesNoneThatRuns();
    void movesNoneOverAnother();
    void leavesTheOldOneWhenTheNewOneDoesNotStart();

private:
    QString path(const QString &name) const { return m_folder->filePath(name); }
    void fillSource(const QByteArray &version);
    bool install(CollectorMove *move = nullptr);
    AppPaths old() const { return AppPaths(path(u"home"_s)); }

    std::unique_ptr<TestFolder> m_folder;
    std::unique_ptr<ServicePlaces> m_places;
    std::unique_ptr<FakeServices> m_services;
    bool m_starts = true; // the copied program
    QString m_error;
};

void ServiceInstallTest::init()
{
    m_folder = std::make_unique<TestFolder>(u"home"_s);
    m_places = std::make_unique<ServicePlaces>(ServicePlaces{
        path(u"source"_s), path(u"programs/collector"_s), AppPaths(m_folder->data(u"data"_s))});
    m_services = std::make_unique<FakeServices>();
    m_starts = true;
    m_error.clear();
    fillSource("one");
}

void ServiceInstallTest::fillSource(const QByteArray &version)
{
    for (const char *name :
         {"highraven-collector.exe", "Qt6Core.dll", "vcruntime140.dll", "sqldrivers/qsqlite.dll",
          "tls/qschannelbackend.dll", "licenses/some.txt", "LICENSE",
          // Not for the service.
          "highraven.exe", "Qt6Widgets.dll", "platforms/qwindows.dll", "mine.txt"})
        QVERIFY(write(path(u"source/"_s + QLatin1StringView(name)), version));
}

bool ServiceInstallTest::install(CollectorMove *move)
{
    ServiceInstall steps(*m_places, *m_services, [this](const QString &program, QString *error) {
        if (m_starts && QFile::exists(program))
            return true;
        *error = u"it does not start"_s;
        return false;
    });
    return steps.install(move, &m_error);
}

void ServiceInstallTest::namesTheService()
{
    const ServicePlaces installed{{}, {}, AppPaths::installedIn(path(u"all"_s))};
    QCOMPARE(installed.name(), u"HighRavenCollector"_s);
    QCOMPARE(installed.data.ports().collector, AppPaths().ports().collector);
    // A test copy never has the name of the installed one, and always the same one.
    QVERIFY(m_places->name().startsWith(u"HighRavenCollector-"_s));
    QCOMPARE(m_places->name(), (ServicePlaces{{}, {}, AppPaths(m_folder->data(u"data"_s))}.name()));
    QVERIFY(m_places->name() != (ServicePlaces{{}, {}, AppPaths(path(u"other"_s))}.name()));
}

void ServiceInstallTest::installs()
{
    QVERIFY2(install(), qPrintable(m_error));
    QCOMPARE(m_services->log, (QStringList{u"set"_s, u"start"_s}));
    const QString command = m_services->service->command;
    QVERIFY2(command.startsWith(u'"' + m_places->program().replace(u'/', u'\\') + u"\" "_s),
             qPrintable(command));
    QVERIFY2(command.endsWith(u"service run"_s), qPrintable(command));
    QVERIFY(command.contains(u"--data"_s));

    const QDir copy(m_places->programs);
    for (const char *name :
         {"highraven-collector.exe", "Qt6Core.dll", "vcruntime140.dll", "sqldrivers/qsqlite.dll",
          "tls/qschannelbackend.dll", "licenses/some.txt", "LICENSE"})
        QVERIFY2(copy.exists(QLatin1StringView(name)), name);
    for (const char *name : {"highraven.exe", "Qt6Widgets.dll", "platforms", "mine.txt"})
        QVERIFY2(!copy.exists(QLatin1StringView(name)), name);
    QCOMPARE(QDir(path(u"programs"_s)).entryList(QDir::AllEntries | QDir::NoDotAndDotDot),
             QStringList{u"collector"_s});
}

void ServiceInstallTest::needsEveryFile()
{
    QVERIFY(QFile::remove(path(u"source/tls/qschannelbackend.dll"_s)));
    QVERIFY(!install());
    QVERIFY2(m_error.contains(u"qschannelbackend"_s), qPrintable(m_error));
    QVERIFY(m_services->log.isEmpty());
    QVERIFY(!QFile::exists(path(u"programs"_s)));
}

void ServiceInstallTest::doesNotInstallWhatDoesNotStart()
{
    m_starts = false;
    QVERIFY(!install());
    QCOMPARE(m_error, u"it does not start"_s);
    QVERIFY(m_services->log.isEmpty());
    QVERIFY(!QFile::exists(m_places->programs + u".new"_s));
}

void ServiceInstallTest::upgrades()
{
    QVERIFY2(install(), qPrintable(m_error));
    m_services->log.clear();
    fillSource("two");
    QVERIFY(QFile::remove(path(u"source/LICENSE"_s)));
    QVERIFY2(install(), qPrintable(m_error));
    QCOMPARE(m_services->log, (QStringList{u"stop"_s, u"set"_s, u"start"_s}));
    QCOMPARE(read(m_places->program()), QByteArray("two"));
    QVERIFY(!QFile::exists(m_places->programs + u"/LICENSE"_s)); // nothing of the old one
    QVERIFY(!QFile::exists(m_places->programs + u".old"_s));
}

void ServiceInstallTest::goesOnWhenAnUpgradeFails_data()
{
    QTest::addColumn<bool>("starts");
    QTest::addColumn<QString>("refuses");
    QTest::addColumn<QByteArray>("program");
    QTest::newRow("the new one does not start") << false << QString() << QByteArray("one");
    QTest::newRow("the old one does not stop") << true << u"stop"_s << QByteArray("one");
    QTest::newRow("Windows refuses") << true << u"set"_s << QByteArray("two");
}

void ServiceInstallTest::goesOnWhenAnUpgradeFails()
{
    QFETCH(bool, starts);
    QFETCH(QString, refuses);
    QFETCH(QByteArray, program);
    QVERIFY2(install(), qPrintable(m_error));
    fillSource("two");
    m_starts = starts;
    m_services->refuses = refuses;
    QVERIFY(!install());
    QVERIFY(!m_error.isEmpty());
    QCOMPARE(m_services->service->state, ServiceInfo::State::Running);
    QCOMPARE(read(m_places->program()), program);
    QVERIFY(!QFile::exists(m_places->programs + u".new"_s));
}

void ServiceInstallTest::setsUpItselfAgain()
{
    QVERIFY2(install(), qPrintable(m_error));
    m_places->source = m_places->programs;
    QVERIFY2(install(), qPrintable(m_error));
    QCOMPARE(read(m_places->program()), QByteArray("one"));
    QCOMPARE(m_services->service->state, ServiceInfo::State::Running);
}

void ServiceInstallTest::uninstalls()
{
    QString left;
    ServiceInstall steps(*m_places, *m_services, {});
    QVERIFY(!steps.uninstall(&left, &m_error));
    QVERIFY2(m_error.contains(m_places->name()), qPrintable(m_error));

    QVERIFY2(install(), qPrintable(m_error));
    QVERIFY(write(m_places->data.dataFolder(App::Collector) + u"/collector.db"_s, "data"));
    QVERIFY2(steps.uninstall(&left, &m_error), qPrintable(m_error));
    QCOMPARE(left, QString());
    QVERIFY(!m_services->service);
    QVERIFY(!QFile::exists(m_places->programs));
    QVERIFY(QFile::exists(m_places->data.dataFolder(App::Collector) + u"/collector.db"_s));

    // The program cannot delete itself.
    QVERIFY2(install(), qPrintable(m_error));
    ServicePlaces own = *m_places;
    own.source = own.programs;
    QVERIFY(ServiceInstall(own, *m_services, {}).uninstall(&left, &m_error));
    QCOMPARE(left, own.programs);
}

void ServiceInstallTest::movesACollector()
{
    const QString from = old().dataFolder(App::Collector);
    const QString to = m_places->data.dataFolder(App::Collector);
    QVERIFY(makeCollector(old()));
    const QByteArray key = read(from + u"/identity.pem"_s);
    QVERIFY(!key.isEmpty());

    auto move = CollectorMove::prepare(old(), &m_error);
    QVERIFY2(move != nullptr, qPrintable(m_error));
    QVERIFY2(install(move.get()), qPrintable(m_error));
    QVERIFY(QFile::exists(from + u"/identity.pem"_s)); // until the service runs
    const QString aside = move->setAside(&m_error);
    QVERIFY2(!aside.isEmpty(), qPrintable(m_error));
    move.reset();

    QCOMPARE(read(to + u"/identity.pem"_s), key);
    QVERIFY(isPrivate(to + u"/identity.pem"_s));
    QVERIFY(!QFile::exists(from + u"/collector.db"_s));
    QVERIFY(!QFile::exists(from + u"/identity.pem"_s));
    QVERIFY(!QFile::exists(from + u"/pairing.json"_s)); // this computer's programs would ask there
    QCOMPARE(read(aside + u"/identity.pem"_s), key);
    QVERIFY(QFile::exists(aside + u"/collector.db"_s));

    Collector moved(m_places->data, {});
    QVERIFY2(moved.start() == InstanceLock::Result::Taken, qPrintable(moved.errorString()));
    QCOMPARE(moved.name(), u"Old"_s);
}

void ServiceInstallTest::movesNoneThatRuns()
{
    QVERIFY(!CollectorMove::prepare(old(), &m_error));
    QVERIFY2(m_error.contains(u"no collector"_s), qPrintable(m_error));
    QVERIFY(makeCollector(old()));
    Collector collector(old(), {});
    QCOMPARE(collector.start(), InstanceLock::Result::Taken);
    QVERIFY(!CollectorMove::prepare(old(), &m_error));
    QVERIFY2(m_error.contains(u"runs"_s), qPrintable(m_error));
}

void ServiceInstallTest::movesNoneOverAnother()
{
    QVERIFY(makeCollector(old()));
    QVERIFY(makeCollector(m_places->data));
    const QString kept = m_places->data.dataFolder(App::Collector) + u"/identity.pem"_s;
    const QByteArray key = read(kept);
    const auto move = CollectorMove::prepare(old(), &m_error);
    QVERIFY2(move != nullptr, qPrintable(m_error));
    QVERIFY(!install(move.get()));
    QVERIFY2(m_error.contains(u"already"_s), qPrintable(m_error));
    QCOMPARE(read(kept), key);
}

void ServiceInstallTest::leavesTheOldOneWhenTheNewOneDoesNotStart()
{
    QVERIFY(makeCollector(old()));
    auto move = CollectorMove::prepare(old(), &m_error);
    QVERIFY2(move != nullptr, qPrintable(m_error));
    m_services->refuses = u"start"_s;
    QVERIFY(!install(move.get()));
    move.reset();
    QCOMPARE(m_error, u"no start"_s);
    QVERIFY(!m_services->service); // or Windows would start it again
    QVERIFY(!QFile::exists(m_places->data.dataFolder(App::Collector) + u"/identity.pem"_s));
    Collector collector(old(), {});
    QCOMPARE(collector.start(), InstanceLock::Result::Taken);
}

HIGHRAVEN_TLS_TEST_MAIN(ServiceInstallTest)
#include "tst_serviceinstall.moc"
