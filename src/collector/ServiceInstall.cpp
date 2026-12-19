#include "collector/ServiceInstall.h"

#include "collector/CollectorMove.h"

#include <QDeadlineTimer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QThread>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

const QString kProgram = u"highraven-collector.exe"_s;
// A service that has just stopped still has its files open for a moment.
constexpr auto kFilesInUse = 10s;

QString native(const QString &path)
{
    return QDir::toNativeSeparators(path);
}

bool untilFree(const std::function<bool()> &step)
{
    const QDeadlineTimer deadline(kFilesInUse);
    while (!step()) {
        if (deadline.hasExpired())
            return false;
        QThread::sleep(100ms);
    }
    return true;
}

bool removeFolder(const QString &path)
{
    return !QFileInfo::exists(path) || QDir(path).removeRecursively();
}

} // namespace

QString ServicePlaces::name() const
{
    const QString name = u"HighRavenCollector"_s;
    // The mark of its folder, as in the names that the whole computer shares.
    return data.isTest() ? name + u'-' + data.socketName(App::Collector).section(u'-', -1) : name;
}

QString ServicePlaces::title() const
{
    return data.titled(u"High Raven Collector"_s);
}

QString ServicePlaces::program() const
{
    return programs + u'/' + kProgram;
}

QStringList serviceFiles(const QString &folder, QString *error)
{
    const QDir from(folder);
    const QString plugins[] = {u"sqldrivers"_s, u"tls"_s, u"networkinformation"_s};
    for (const QString &file :
         {kProgram, u"Qt6Core.dll"_s, u"sqldrivers/qsqlite.dll"_s, u"tls/qschannelbackend.dll"_s}) {
        if (!from.exists(file)) {
            *error = u"%1 has no %2, so the service could not run from a copy of it. Use the "
                     "program that the setup installed"_s.arg(native(folder), native(file));
            return {};
        }
    }
    // Qt's parts that it loads (tests/links), the compiler's runtime, and the licenses.
    QStringList files =
        from.entryList({kProgram, u"Qt6Core.dll"_s, u"Qt6HttpServer.dll"_s, u"Qt6Network.dll"_s,
                        u"Qt6Sql.dll"_s, u"Qt6WebSockets.dll"_s, u"icu*.dll"_s, u"concrt*.dll"_s,
                        u"msvcp*.dll"_s, u"vcruntime*.dll"_s, u"LICENSE"_s},
                       QDir::Files);
    for (const QString &plugin : plugins) {
        for (const QString &file : QDir(from.filePath(plugin)).entryList({u"*.dll"_s}, QDir::Files))
            files.append(plugin + u'/' + file);
    }
    for (const QString &file : QDir(from.filePath(u"licenses"_s)).entryList(QDir::Files))
        files.append(u"licenses/"_s + file);
    return files;
}

ServiceInstall::ServiceInstall(ServicePlaces places, ServiceControl &services, Try tryProgram)
    : m_places(std::move(places)), m_services(services), m_try(std::move(tryProgram))
{
}

bool ServiceInstall::isOwnCopy() const
{
    return QFileInfo(m_places.source) == QFileInfo(m_places.programs);
}

bool ServiceInstall::copyPrograms(QString *error)
{
    const QStringList files = serviceFiles(m_places.source, error);
    if (files.isEmpty())
        return false;
    const QString copy = m_places.programs + u".new"_s;
    const auto failed = [&copy] {
        removeFolder(copy);
        return false;
    };
    if (!removeFolder(copy)) { // of one that was interrupted
        *error = u"%1 cannot be deleted"_s.arg(native(copy));
        return false;
    }
    for (const QString &name : files) {
        const QString target = copy + u'/' + name;
        QFile file(m_places.source + u'/' + name);
        if (!QDir().mkpath(QFileInfo(target).path()) || !file.copy(target)) {
            *error = u"%1 cannot be written: %2"_s.arg(native(target), file.errorString());
            return failed();
        }
    }
    return m_try(copy + u'/' + kProgram, error) || failed();
}

bool ServiceInstall::putInPlace(QString *error)
{
    const QString &place = m_places.programs;
    const QString old = place + u".old"_s;
    const bool isUpgrade = QFileInfo::exists(place);
    if (!removeFolder(old) ||
        (isUpgrade && !untilFree([&] { return QDir().rename(place, old); }))) {
        *error = u"a file in %1 is in use"_s.arg(native(place));
        return false;
    }
    if (!QDir().rename(place + u".new"_s, place)) {
        *error = u"%1 cannot be written"_s.arg(native(place));
        if (isUpgrade)
            QDir().rename(old, place);
        return false;
    }
    removeFolder(old); // or the next one does it
    return true;
}

bool ServiceInstall::install(CollectorMove *move, QString *error)
{
    const QString name = m_places.name();
    const auto before = m_services.find(name, error);
    if (!before && !error->isEmpty())
        return false;
    if (!isOwnCopy() && !copyPrograms(error))
        return false;

    const auto failed = [&] {
        removeFolder(m_places.programs + u".new"_s);
        QString ignored;
        if (before && before->state != ServiceInfo::State::Stopped)
            m_services.start(name, &ignored);
        return false;
    };
    if (before && !m_services.stop(name, error))
        return failed();
    if (move && !move->copyTo(m_places.data, error))
        return failed();
    const auto failedAfterMove = [&] {
        if (move)
            move->takeBack();
        return failed();
    };
    if (!isOwnCopy() && !putInPlace(error))
        return failedAfterMove();
    const ServiceDefinition service{
        name, m_places.title(),
        u"Keeps the sessions of AI coding agents on all your computers, for High Raven."_s,
        serviceCommand(m_places.program(),
                       m_places.data.arguments() + QStringList{u"service"_s, u"run"_s})};
    if (!m_services.set(service, error))
        return failedAfterMove();
    if (m_services.start(name, error))
        return true;
    if (move) {
        // Windows would start it again, with data that is the old one's.
        QString ignored;
        m_services.stop(name, &ignored);
        if (!before)
            m_services.remove(name, &ignored);
        move->takeBack();
    }
    return false;
}

bool ServiceInstall::uninstall(QString *left, QString *error)
{
    const QString name = m_places.name();
    const auto service = m_services.find(name, error);
    if (!service) {
        if (error->isEmpty())
            *error = u"there is no service %1"_s.arg(name);
        return false;
    }
    if (!m_services.stop(name, error) || !m_services.remove(name, error))
        return false;
    if (isOwnCopy() || !untilFree([this] { return removeFolder(m_places.programs); }))
        *left = m_places.programs;
    return true;
}

} // namespace highraven
