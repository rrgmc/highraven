#include "watcher/Endpoint.h"

#include "platform/core/AppPaths.h"
#include "platform/core/PrivateWrite.h"

#include <highraven/Version.h>

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>

#include <array>

namespace highraven
{

namespace
{

QByteArray newToken()
{
    std::array<quint32, 8> random;
    QRandomGenerator::system()->fillRange(random.data(), random.size());
    return QByteArray(reinterpret_cast<const char *>(random.data()), sizeof random).toHex();
}

} // namespace

Endpoint::Endpoint(const AppPaths &paths) : m_file(paths.watcherEndpointFile()), m_token(newToken())
{
}

bool Endpoint::forgetPort(const AppPaths &paths, QString *error)
{
    QFile file(paths.watcherEndpointFile());
    if (!file.open(QIODevice::ReadOnly))
        return true; // it has never run
    const QJsonObject old = QJsonDocument::fromJson(file.readAll()).object();
    file.close();
    return Endpoint(paths).write(0, old[u"stopped"].toBool(), error);
}

bool Endpoint::announce(quint16 port, QString *error)
{
    return write(port, false, error);
}

bool Endpoint::withdraw(bool onPurpose, QString *error)
{
    return write(0, onPurpose, error);
}

bool Endpoint::write(quint16 port, bool stopped, QString *error) const
{
    const QJsonObject object{
        {QStringLiteral("port"), port},
        {QStringLiteral("token"), QString::fromLatin1(m_token)},
        {QStringLiteral("stopped"), stopped},
        {QStringLiteral("version"), QLatin1String(kVersion)},
    };
    return writePrivateFile(m_file, QJsonDocument(object).toJson(), error);
}

} // namespace highraven
