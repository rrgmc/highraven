#include "collector/OwnerConnection.h"

#include "protocol/ProtocolVersion.h"
#include "secure/OwnerClient.h"

#include <QDir>
#include <QEventLoop>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

OwnerConnection::OwnerConnection(const AppPaths &paths)
    : m_client(ownerClient(paths.dataFolder(App::Collector), &m_error))
{
    if (m_client)
        m_client->setHeader(kProtocolHeader, QByteArray::number(protocolVersion()));
}

PinnedAnswer OwnerConnection::ask(const QByteArray &method, const QByteArray &path,
                                  const QJsonObject &body)
{
    PinnedAnswer answer;
    if (!m_client)
        return answer;
    QEventLoop loop;
    QObject::connect(m_client->send(method, path, body, 5s), &PinnedReply::finished, &loop,
                     [&answer, &loop](const PinnedAnswer &given) {
                         answer = given;
                         loop.quit();
                     });
    loop.exec();
    if (answer.result != PinnedAnswer::Result::Answered) {
        answer.status = 0;
        m_error = answer.error;
    }
    return answer;
}

QString OwnerConnection::place() const
{
    return m_client ? u"port %1 of this computer"_s.arg(m_client->port()) : QString();
}

} // namespace highraven
