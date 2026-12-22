#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QTcpServer>

namespace highraven
{

// Takes the hooks' requests on loopback. A request with the right token gets its 202, with no body,
// as soon as all of it is here, before anything looks at what it holds: the hook waits 200 ms for
// everything, and the session may wait for the hook.
//
// It speaks just enough HTTP for that: one POST /hook for each connection.
class HookListener : public QObject
{
    Q_OBJECT

public:
    explicit HookListener(const QByteArray &token, QObject *parent = nullptr);

    // Listens on `port`, or on any free one when another program has it.
    bool listen(quint16 port);
    quint16 port() const { return m_server.serverPort(); }
    QString errorString() const { return m_server.errorString(); }
    // Takes no more connections, and drops the requests that are not whole: their hooks spool.
    void close();

signals:
    // A whole request, already answered.
    void received(const QByteArray &body, const QDateTime &arrived);

private:
    struct Request {
        QByteArray data;
        qsizetype bodyStart = -1; // once the header is whole
        qsizetype bodySize = 0;
    };

    void accept();
    void read(QTcpSocket *socket);
    void forget(QTcpSocket *socket);
    // The status to answer a whole header with, or 0 when the body may come.
    int checkHeader(Request &request) const;
    void answer(QTcpSocket *socket, int status);

    QByteArray m_authorization;
    QTcpServer m_server;
    QHash<QTcpSocket *, Request> m_requests;
    qsizetype m_strangers = 0; // those of them without a whole header yet
};

} // namespace highraven
