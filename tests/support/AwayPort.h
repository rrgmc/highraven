#pragma once

#include <QTcpServer>
#include <QTcpSocket>

namespace highraven::testing
{

// Takes the port of a collector that a test has stopped, and ends each connection at once. With
// nobody there, Windows takes about 4 s to refuse one (docs/platforms.md), and a program looks
// several times. tst_pinnedclient and the tests of whole programs ask at a port that is closed.
class AwayPort
{
public:
    AwayPort()
    {
        QObject::connect(&m_server, &QTcpServer::newConnection, &m_server, [this] {
            while (QTcpSocket *socket = m_server.nextPendingConnection()) {
                socket->abort();
                socket->deleteLater();
            }
        });
    }

    // In vain when another program was faster. Then a test only takes longer.
    void take(quint16 port)
    {
        leave();
        m_server.listen(QHostAddress::LocalHost, port);
    }
    void leave() { m_server.close(); }

private:
    QTcpServer m_server;
};

} // namespace highraven::testing
