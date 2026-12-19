#include "reporter/Endpoint.h"

#include "platform/core/AppPaths.h"
#include "platform/core/PrivateWrite.h"

#include <highraven/Version.h>

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>

#include <algorithm>
#include <array>

namespace highraven
{

namespace
{

bool isToken(const QByteArray &text)
{
    return text.size() == 64 && std::all_of(text.cbegin(), text.cend(), [](char c) {
               return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
           });
}

} // namespace

Endpoint::Endpoint(const AppPaths &paths) : m_file(paths.reporterEndpointFile())
{
    QFile file(m_file);
    if (file.open(QIODevice::ReadOnly))
        m_token = QJsonDocument::fromJson(file.readAll()).object()[u"token"].toString().toLatin1();
    if (!isToken(m_token)) {
        std::array<quint32, 8> random;
        QRandomGenerator::system()->fillRange(random.data(), random.size());
        m_token = QByteArray(reinterpret_cast<const char *>(random.data()), sizeof random).toHex();
    }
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
