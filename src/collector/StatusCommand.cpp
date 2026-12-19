#include "collector/StatusCommand.h"

#include "collector/CollectorConfig.h"
#include "platform/core/Console.h"
#include "protocol/ProtocolVersion.h"
#include "protocol/Session.h"

#include <QDir>
#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>

#include <memory>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

struct Answer {
    int status = 0; // 0 when there was none
    QJsonObject json;
};

Answer get(QNetworkAccessManager &network, const QString &url, const QString &token)
{
    QNetworkRequest request{QUrl(url)};
    request.setTransferTimeout(5s);
    request.setRawHeader(kProtocolHeader, QByteArray::number(protocolVersion()));
    if (!token.isEmpty())
        request.setRawHeader("Authorization", "Bearer " + token.toUtf8());
    const std::unique_ptr<QNetworkReply> reply(network.get(request));
    QEventLoop loop;
    QObject::connect(reply.get(), &QNetworkReply::finished, &loop, &QEventLoop::quit);
    if (!reply->isFinished())
        loop.exec();
    return {reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(),
            QJsonDocument::fromJson(reply->readAll()).object()};
}

} // namespace

int printCollectorStatus(const AppPaths &paths)
{
    const QString folder = QDir::toNativeSeparators(paths.dataFolder(App::Collector));
    QString error;
    const auto config = CollectorConfig::load(paths, error);
    if (!config) {
        printErrorLine(error);
        return 1;
    }
    const QString address =
        u"http://127.0.0.1:%1"_s.arg(config->port.value_or(paths.ports().collector));
    QNetworkAccessManager network;
    network.setProxy(QNetworkProxy::NoProxy);
    // Without the token, until it is known who answers.
    const Answer health = get(network, address + u"/healthz"_s, {});
    if (health.status != 200 || health.json.value("app"_L1) != "highraven-collector"_L1) {
        printLine(u"not running: nothing answers at %1 (data in %2)"_s.arg(address, folder));
        return 1;
    }
    printLine(u"running: version %1 at %2 (data in %3)"_s.arg(
        health.json.value("version"_L1).toString(), address, folder));

    const Answer sessions = get(network, address + u"/sessions"_s, config->token);
    if (sessions.status != 200) {
        printLine(config->token.isEmpty() ? u"no token is set, so it refuses every request"_s
                                          : u"it refuses the token of this folder's config.json"_s);
        return 0;
    }
    int working = 0;
    int waiting = 0;
    const QJsonArray array = sessions.json.value("sessions"_L1).toArray();
    for (const auto &value : array) {
        const Session session = Session::fromJson(value.toObject());
        working += session.state == SessionState::Working ? 1 : 0;
        waiting += session.state == SessionState::NeedsInput ? 1 : 0;
    }
    printLine(u"%1 sessions: %2 working, %3 waiting for input"_s.arg(array.size())
                  .arg(working)
                  .arg(waiting));
    return 0;
}

} // namespace highraven
