#pragma once

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpServer>
#include <QTcpSocket>

#include <functional>
#include <optional>

namespace highraven::testing
{

// A collector that answers as a test tells it to, on a port of this machine.
class FakeCollector : public QObject
{
    Q_OBJECT

public:
    struct Request {
        QByteArray method;
        QByteArray path;
        QHash<QByteArray, QByteArray> headers; // names in lower case
        QByteArray body;

        QStringList ids() const
        {
            QStringList ids;
            const QJsonArray sent =
                QJsonDocument::fromJson(body).object()[QStringLiteral("events")].toArray();
            for (const QJsonValue &event : sent)
                ids.append(event[QStringLiteral("id")].toString());
            return ids;
        }
    };
    struct Answer {
        int status = 200;
        QByteArray body = {};
        QByteArray headers = {}; // more of them, each with its line end
        bool cut = false;        // the connection breaks in the middle of it
    };
    // Nothing: no answer at all.
    using Answers = std::function<std::optional<Answer>(const Request &)>;

    FakeCollector()
    {
        connect(&m_server, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *socket = m_server.nextPendingConnection()) {
                connect(socket, &QTcpSocket::readyRead, this, [this, socket] { read(socket); });
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            }
        });
    }

    // Again on the same port after the first time.
    void listen()
    {
        if (!m_server.listen(QHostAddress::LocalHost, m_port))
            qFatal("cannot listen: %s", qPrintable(m_server.errorString()));
        m_port = m_server.serverPort();
    }
    void close()
    {
        m_server.close();
        const auto sockets = m_server.findChildren<QTcpSocket *>();
        for (QTcpSocket *socket : sockets)
            socket->abort();
    }
    QString address() const { return QStringLiteral("http://127.0.0.1:%1").arg(m_port); }

    // While it is away, something in front of it answers. Unlike with a closed port, whose end
    // Windows waits 2 s for, that shows at once.
    bool isAway = false;

    static Answer healthy() { return {.body = R"({"app":"highraven-collector","protocol":1})"}; }

    // For POST /events. It takes all of them unless a test says something else.
    Answers events = [](const Request &) { return Answer{.body = R"({"refused":[]})"}; };
    Answers health = [](const Request &) { return healthy(); };

    QList<Request> requests;
    // The IDs of the events that were answered for with 200, in their order.
    QStringList taken;

private:
    void read(QTcpSocket *socket)
    {
        QByteArray &data = m_data[socket];
        data += socket->readAll();
        while (true) {
            const qsizetype end = data.indexOf("\r\n\r\n");
            if (end < 0)
                return;
            Request request;
            const QList<QByteArray> lines = data.first(end).split('\n');
            request.method = lines[0].split(' ').value(0);
            request.path = lines[0].split(' ').value(1);
            for (const QByteArray &line : lines.sliced(1)) {
                const qsizetype colon = line.indexOf(':');
                request.headers.insert(line.first(colon).trimmed().toLower(),
                                       line.sliced(colon + 1).trimmed());
            }
            const qsizetype size = request.headers.value("content-length").toLongLong();
            if (data.size() < end + 4 + size)
                return;
            request.body = data.sliced(end + 4, size);
            data.remove(0, end + 4 + size);
            requests.append(request);
            const auto answer = isAway ? Answer{.status = 502, .body = {}, .headers = {}}
                                : request.path.endsWith("/healthz") ? health(request)
                                                                    : events(request);
            if (!answer)
                return;
            if (answer->status == 200 && !answer->cut)
                taken += request.ids();
            socket->write(
                "HTTP/1.1 " + QByteArray::number(answer->status) +
                " x\r\nContent-Type: application/json\r\nContent-Length: " +
                QByteArray::number(answer->body.size()) + "\r\n" + answer->headers + "\r\n" +
                (answer->cut ? answer->body.first(answer->body.size() / 2) : answer->body));
            if (answer->cut) {
                socket->disconnectFromHost();
                return;
            }
        }
    }

    QTcpServer m_server;
    quint16 m_port = 0;
    QHash<QTcpSocket *, QByteArray> m_data;
};

} // namespace highraven::testing
