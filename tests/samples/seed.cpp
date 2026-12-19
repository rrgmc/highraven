// Fills a test collector with invented sessions, in every state, to look at in the UI:
//
//   highraven-collector run --data <a scratch folder>
//   highraven_seed <the same folder> [<how many more sessions>]
//   highraven --data <the same folder>
//
// It takes the port and the token from the folder's collector/config.json. It refuses the user's
// own folder, whose database would keep the sessions.
#include "SampleSessions.h"
#include "platform/core/AppPaths.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>

#include <algorithm>
#include <cstdio>

using namespace highraven;

namespace
{

int fail(const QString &message)
{
    std::fprintf(stderr, "%s\n", qPrintable(message));
    return 1;
}

// Gives what is wrong, or nothing.
QString post(QNetworkAccessManager &network, const QUrl &url, const QString &token,
             const QList<Event> &events)
{
    QJsonArray array;
    for (const Event &event : events)
        array.append(event.toJson());
    QNetworkRequest request(url);
    request.setRawHeader("Authorization", "Bearer " + token.toUtf8());
    request.setRawHeader("Highraven-Protocol", "1");
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setTransferTimeout(std::chrono::seconds(30));
    QNetworkReply *reply =
        network.post(request, QJsonDocument(QJsonObject{{"events", array}}).toJson());
    QObject::connect(reply, &QNetworkReply::finished, qApp, &QCoreApplication::quit);
    QCoreApplication::exec();
    reply->deleteLater();
    if (reply->error() != QNetworkReply::NoError)
        return reply->errorString();
    const auto refused = QJsonDocument::fromJson(reply->readAll()).object().value("refused");
    return refused.toArray().isEmpty() ? QString() : QStringLiteral("some events were refused");
}

} // namespace

int main(int argc, char *argv[])
{
    const QCoreApplication application(argc, argv);
    const QStringList arguments = QCoreApplication::arguments();
    if (arguments.size() < 2 || arguments.size() > 3)
        return fail(QStringLiteral("usage: highraven_seed <data folder> [<more sessions>]"));

    const AppPaths paths(arguments.at(1));
    QFile file(paths.configFile(App::Collector));
    if (!file.exists()) // first: to Qt two files that are not there are the same
        return fail(
            QStringLiteral("there is no collector in this folder: %1").arg(file.fileName()));
    if (QFileInfo(file) == QFileInfo(AppPaths(QString()).configFile(App::Collector)))
        return fail(QStringLiteral("this is your own data folder: use a scratch one"));
    if (!file.open(QIODevice::ReadOnly))
        return fail(QStringLiteral("%1: %2").arg(file.fileName(), file.errorString()));
    const QJsonObject config = QJsonDocument::fromJson(file.readAll()).object();
    const int port = config.value("port").toInt(paths.ports().collector);

    const Time now =
        std::chrono::floor<std::chrono::milliseconds>(std::chrono::system_clock::now());
    QList<Event> events = samples::events(now);
    if (arguments.size() == 3)
        events += samples::manyEvents(arguments.at(2).toInt(), now);

    QNetworkAccessManager network;
    network.setProxy(QNetworkProxy::NoProxy);
    const QUrl url(QStringLiteral("http://127.0.0.1:%1/events").arg(port));
    constexpr qsizetype batch = 500;
    for (qsizetype at = 0; at < events.size(); at += batch) {
        const QString error =
            post(network, url, config.value("token").toString(), events.mid(at, batch));
        if (!error.isEmpty())
            return fail(error);
    }
    std::printf("%d events\n", int(events.size()));
    return 0;
}
