#include "secure/TestServer.h"

#include "secure/PrivateStore.h"
#include "secure/StoredKey.h"
#include "secure/Tls.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QFileInfo>
#include <QTemporaryDir>

#include <map>
#include <memory>

namespace highraven
{

namespace
{

struct Made {
    CollectorIdentity identity;
    QByteArray file;
};

std::map<QString, Made> &madeIdentities()
{
    static std::map<QString, Made> made;
    return made;
}

const Made &madeIdentity(const QString &name)
{
    auto &made = madeIdentities();
    const auto found = made.find(name);
    if (found != made.end())
        return found->second;
    const QTemporaryDir folder;
    QString error;
    const std::optional<CollectorIdentity> identity =
        CollectorIdentity::open(folder.path(), CollectorIdentity::WhenMissing::Create, &error);
    const std::optional<QByteArray> file =
        readPrivate(CollectorIdentity::fileIn(folder.path()), &error);
    if (!identity || !file)
        qFatal("No identity: %s", qPrintable(error));
    // So a test program that says nothing about TLS leaves nothing behind either.
    if (made.empty())
        qAddPostRoutine(forgetTestIdentities);
    return made.emplace(name, Made{*identity, *file}).first->second;
}

} // namespace

void forgetTestIdentities()
{
    QString error;
    for (const auto &[name, made] : madeIdentities()) {
        if (!removeStoredKey(made.identity, &error))
            qWarning("A key is left in the key store: %s", qPrintable(error));
    }
    madeIdentities().clear();
}

const CollectorIdentity &testIdentity(const QString &name)
{
    return madeIdentity(name).identity;
}

void putTestIdentity(const QString &folder, const QString &name)
{
    const QString file = CollectorIdentity::fileIn(folder);
    QString error;
    if (!QFileInfo::exists(file) && !writePrivate(file, madeIdentity(name).file, &error))
        qFatal("No identity: %s", qPrintable(error));
}

PinnedAnswer waitFor(PinnedReply *reply)
{
    PinnedAnswer answer;
    QEventLoop loop;
    QObject::connect(reply, &PinnedReply::finished, &loop, [&](const PinnedAnswer &given) {
        answer = given;
        loop.quit();
    });
    loop.exec(); // the reply has a limit of its own
    return answer;
}

TlsTestServer::TlsTestServer(const CollectorIdentity &identity, Handler handler)
    : m_server(new QSslServer(this)), m_handler(std::move(handler))
{
    m_server->setSslConfiguration(serverTls(identity));
    if (!m_server->listen(QHostAddress::LocalHost) || !bind(m_server))
        qFatal("The test's server cannot listen");
}

bool TlsTestServer::handleRequest(const QHttpServerRequest &request,
                                  QHttpServerResponder &responder)
{
    ++m_requests;
    m_handler(request, std::move(responder));
    return true;
}

ListeningServer::ListeningServer(const QSslConfiguration &tls)
{
    m_server.setSslConfiguration(tls);
    connect(&m_server, &QTcpServer::pendingConnectionAvailable, this, [this] {
        while (QTcpSocket *next = m_server.nextPendingConnection()) {
            ++m_connections;
            m_socket = qobject_cast<QSslSocket *>(next);
            connect(next, &QIODevice::readyRead, this,
                    [this, next] { m_received += next->readAll(); });
        }
    });
    if (!m_server.listen(QHostAddress::LocalHost))
        qFatal("The test's server cannot listen");
}

} // namespace highraven
