#pragma once

#include "TestBoard.h"
#include "collector/Api.h"
#include "collector/LiveStream.h"
#include "collector/QtHttpServer.h"

#include <QEventLoop>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>

namespace highraven::testing
{

inline const QString kToken = QStringLiteral("a-token-for-tests");

// The whole collector but its start, on a free port, or on the one given.
class TestServer
{
public:
    explicit TestServer(const LiveStream::Timing &timing = {},
                        const QTimeZone &timeZone = QTimeZone::UTC, quint16 port = 0)
        : board({}, timeZone),
          stream(*board, timing),
          m_api(*board, stream, AccessList(kToken)),
          server([this](const HttpRequest &request) { return m_api.answer(request); })
    {
        m_network.setProxy(QNetworkProxy::NoProxy);
        if (!server.listen(QHostAddress::LocalHost, port))
            qFatal("cannot listen: %s", qPrintable(server.errorString()));
    }

    QUrl url(const QString &path) const
    {
        return QUrl(QStringLiteral("http://127.0.0.1:%1%2").arg(server.port()).arg(path));
    }

    QNetworkRequest request(const QString &path) const
    {
        QNetworkRequest request(url(path));
        request.setRawHeader("Authorization", "Bearer " + kToken.toUtf8());
        request.setRawHeader("Highraven-Protocol", "1");
        return request;
    }

    struct Answer {
        int status = 0;
        QJsonObject json;
        QNetworkReply *reply = nullptr;
    };

    Answer send(const QByteArray &method, const QNetworkRequest &request, const QByteArray &body)
    {
        QNetworkRequest typed = request;
        typed.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        QNetworkReply *reply = m_network.sendCustomRequest(typed, method, body);
        reply->setParent(&m_network);
        QEventLoop loop;
        QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        loop.exec();
        return {reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(),
                QJsonDocument::fromJson(reply->readAll()).object(), reply};
    }

    Answer send(const QByteArray &method, const QString &path, const QJsonObject &body = {})
    {
        return send(method, request(path),
                    body.isEmpty() ? QByteArray() : QJsonDocument(body).toJson());
    }

    Answer get(const QString &path) { return send("GET", path); }

    TestBoard board;
    LiveStream stream;

private:
    Api m_api;

public:
    QtHttpServer server;

private:
    QNetworkAccessManager m_network;
};

} // namespace highraven::testing
