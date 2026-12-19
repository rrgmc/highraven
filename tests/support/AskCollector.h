#pragma once

#include "platform/core/AppPaths.h"
#include "protocol/ProtocolVersion.h"
#include "secure/OwnerClient.h"
#include "secure/PinnedClient.h"
#include "secure/Tls.h"

#include <QEventLoop>
#include <QJsonObject>

namespace highraven::testing
{

// Asks the collector program that runs with this data folder, as its owner, and waits for the
// answer. Its error says what went wrong when there was none.
inline PinnedAnswer askCollector(const AppPaths &paths, const QByteArray &method,
                                 const QByteArray &path, const QJsonObject &body = {})
{
    static const bool hasTls = useSystemTls();
    PinnedAnswer answer;
    if (!hasTls) {
        answer.error = QStringLiteral("this system has no TLS");
        return answer;
    }
    const auto client = ownerClient(paths.dataFolder(App::Collector), &answer.error);
    if (!client)
        return answer;
    client->setHeader(kProtocolHeader, QByteArray::number(protocolVersion()));
    QEventLoop loop;
    QObject::connect(client->send(method, path, body, std::chrono::seconds(30)),
                     &PinnedReply::finished, &loop, [&](const PinnedAnswer &given) {
                         answer = given;
                         loop.quit();
                     });
    loop.exec();
    return answer;
}

} // namespace highraven::testing
