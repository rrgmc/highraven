#include "FakeServer.h"

#include <QTcpSocket>
#include <QTimer>

#include <chrono>
#include <memory>

namespace highraven::testing
{

using namespace std::chrono_literals;

FakeServer::FakeServer(Handler handler) : m_handler(std::move(handler))
{
    if (!listen(QHostAddress::LocalHost, 0))
        qFatal("cannot listen: %s", qPrintable(errorString()));
    connect(this, &QTcpServer::newConnection, this, [this] {
        while (QTcpSocket *socket = nextPendingConnection()) {
            const auto received = std::make_shared<QByteArray>();
            connect(socket, &QTcpSocket::readyRead, this, [this, socket, received] {
                received->append(socket->readAll());
                read(socket, *received);
            });
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        }
    });
}

QString FakeServer::address() const
{
    return QStringLiteral("http://127.0.0.1:%1").arg(serverPort());
}

void FakeServer::read(QTcpSocket *socket, QByteArray &received)
{
    while (true) {
        const qsizetype end = received.indexOf("\r\n\r\n");
        if (end < 0)
            return;
        FakeRequest request;
        const QByteArrayList lines = received.first(end).replace("\r\n", "\n").split('\n');
        const QByteArrayList first = lines.first().split(' ');
        request.method = first.value(0);
        const QByteArray target = first.value(1);
        const qsizetype mark = target.indexOf('?');
        request.path = mark < 0 ? target : target.first(mark);
        request.query = mark < 0 ? QByteArray() : target.sliced(mark + 1);
        for (const QByteArray &line : lines.sliced(1)) {
            const qsizetype colon = line.indexOf(':');
            request.headers.insert(line.first(colon).toLower(), line.sliced(colon + 1).trimmed());
        }
        const qsizetype size = request.headers.value("content-length").toLongLong();
        if (received.size() < end + 4 + size)
            return;
        request.body = received.sliced(end + 4, size);
        received.remove(0, end + 4 + size);
        answer(socket, request);
    }
}

void FakeServer::answer(QTcpSocket *socket, const FakeRequest &request)
{
    const FakeReply reply = m_handler ? m_handler(request) : FakeReply{404, {}, {}, {}};
    if (reply.way == FakeReply::Way::Nothing)
        return;
    if (reply.way == FakeReply::Way::Drop) {
        socket->abort();
        return;
    }
    QByteArray head = "HTTP/1.1 " + QByteArray::number(reply.status) + " Status\r\n";
    for (const auto &[name, value] : reply.headers)
        head += name + ": " + value + "\r\n";
    const bool isDrip = reply.way == FakeReply::Way::Drip;
    head += "Content-Length: " + QByteArray::number(isDrip ? 1'000'000 : reply.body.size()) +
            "\r\n\r\n";
    socket->write(head);
    if (isDrip) {
        auto *timer = new QTimer(socket);
        QObject::connect(timer, &QTimer::timeout, socket, [socket] { socket->write(" "); });
        timer->start(10ms);
        return;
    }
    if (reply.way == FakeReply::Way::DropInside) {
        socket->write(reply.body.first(reply.body.size() / 2));
        socket->disconnectFromHost();
        return;
    }
    socket->write(reply.body);
}

} // namespace highraven::testing
