#include "ui/data/LocalCollector.h"

#include <QFile>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkRequest>

#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// What a config file holds: nothing when there is none.
QJsonObject readConfig(const QString &path, QString &problem)
{
    QFile file(path);
    if (!file.exists())
        return {};
    if (!file.open(QIODevice::ReadOnly)) {
        problem = LocalCollector::tr("%1 cannot be read: %2").arg(path, file.errorString());
        return {};
    }
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &error);
    if (!document.isObject()) {
        problem = LocalCollector::tr("%1 is not valid: %2")
                      .arg(path, error.error == QJsonParseError::NoError
                                     ? LocalCollector::tr("it is not a JSON object")
                                     : error.errorString());
        return {};
    }
    return document.object();
}

bool isThisMachine(const QUrl &address)
{
    const QString host = address.host();
    return host.compare("localhost"_L1, Qt::CaseInsensitive) == 0 ||
           QHostAddress(host).isLoopback();
}

} // namespace

LocalCollector::LocalCollector(const AppPaths &paths, QObject *parent)
    : CollectorChoice(parent), m_paths(paths)
{
    const Found found = look();
    m_entry = found.entry;
    m_token = found.token;
    m_problem = found.problem;
}

LocalCollector::Found LocalCollector::look() const
{
    Found found;
    const QJsonObject own =
        readConfig(m_paths.configFile(App::Ui), found.problem).value("collector"_L1).toObject();
    if (!found.problem.isEmpty())
        return found;

    CollectorEntry entry{u"local"_s, tr("This computer"), {}};
    if (!own.isEmpty()) {
        entry.address = QUrl(own.value("address"_L1).toString(), QUrl::StrictMode);
        found.token = own.value("token"_L1).toString().trimmed();
        if (const QString name = own.value("name"_L1).toString().trimmed(); !name.isEmpty())
            entry.name = name;
        if (entry.address.scheme() != "http"_L1 || !isThisMachine(entry.address)) {
            found.problem = tr("%1 must name a collector of this computer, such as "
                               "http://127.0.0.1:47611.")
                                .arg(m_paths.configFile(App::Ui));
            return found;
        }
    } else {
        const QJsonObject config = readConfig(m_paths.configFile(App::Collector), found.problem);
        if (!found.problem.isEmpty())
            return found;
        const int port = config.value("port"_L1).toInt();
        entry.address.setScheme(u"http"_s);
        entry.address.setHost(u"127.0.0.1"_s);
        entry.address.setPort(port > 0 && port <= 65535 ? port : m_paths.ports().collector);
        found.token = config.value("token"_L1).toString().trimmed();
    }
    if (found.token.isEmpty()) {
        found.problem = tr("No collector is set up on this computer: %1 has no token.")
                            .arg(m_paths.configFile(own.isEmpty() ? App::Collector : App::Ui));
        return found;
    }
    found.entry = entry;
    return found;
}

QList<CollectorEntry> LocalCollector::collectors() const
{
    return m_entry ? QList{*m_entry} : QList<CollectorEntry>();
}

void LocalCollector::choose(const QString &id)
{
    if (!m_entry || m_entry->id != id || !std::exchange(m_automatic, false))
        return;
    emit changed();
}

void LocalCollector::chooseAutomatically()
{
    if (!std::exchange(m_automatic, true))
        emit changed();
}

void LocalCollector::refresh()
{
    const Found found = look();
    const bool isOther = found.entry != m_entry || found.token != m_token;
    if (!isOther && found.problem == m_problem)
        return;
    m_entry = found.entry;
    m_token = found.token;
    m_problem = found.problem;
    emit changed();
    if (isOther)
        emit currentChanged();
}

void LocalCollector::authorise(QNetworkRequest &request) const
{
    request.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());
}

} // namespace highraven
