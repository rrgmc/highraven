// The engine's own user agent on the origins that want it, such as Google's sign-in pages, with two
// small web servers in this process: the origin of one is on the list, that of the other is not.
// After tests/web/tst_engine_identity.cpp of Mirante Pages.
#include "support/Wait.h"
#include "web/EngineIdentity.h"
#include "web/WebProfiles.h"

#include <QApplication>
#include <QHash>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QWebEnginePage>
#include <QWebEngineProfile>
#include <QWebEngineScript>

#include <memory>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;

namespace
{

// Keeps the user agent of the last request for each path. /go redirects to `redirectTo`, and any
// other path is a page with an image and a blank frame.
class AgentSite
{
public:
    AgentSite()
    {
        m_server.listen(QHostAddress::LocalHost);
        QObject::connect(&m_server, &QTcpServer::newConnection, &m_server, [this] {
            while (QTcpSocket *socket = m_server.nextPendingConnection()) {
                QObject::connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
                QObject::connect(socket, &QTcpSocket::readyRead, socket, [this, socket] {
                    const QByteArray request = socket->peek(64 * 1024);
                    if (!request.contains("\r\n\r\n"))
                        return;
                    socket->readAll();
                    answer(socket, request);
                });
            }
        });
    }

    QString origin() const { return u"http://127.0.0.1:%1"_s.arg(m_server.serverPort()); }
    QUrl url(const QString &path) const { return QUrl(origin() + path); }

    QHash<QString, QString> agents; // by the path
    QUrl redirectTo;

private:
    void answer(QTcpSocket *socket, const QByteArray &request)
    {
        const QString path = QString::fromLatin1(request.split(' ').value(1));
        for (const QByteArray &line : request.split('\n')) {
            if (line.toLower().startsWith("user-agent:"))
                agents.insert(path, QString::fromLatin1(line.mid(line.indexOf(':') + 1).trimmed()));
        }
        QByteArray head = "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\n";
        QByteArray body = "<html><body><img src='/image'><iframe></iframe></body></html>";
        if (path == "/go"_L1) {
            head = "HTTP/1.1 302 Found\r\nLocation: " + redirectTo.toEncoded() + "\r\n";
            body.clear();
        }
        socket->write(head + "Cache-Control: no-store\r\nConnection: close\r\nContent-Length: " +
                      QByteArray::number(body.size()) + "\r\n\r\n" + body);
        socket->disconnectFromHost();
    }

    QTcpServer m_server;
};

bool load(QWebEnginePage &page, const QUrl &url)
{
    QSignalSpy loaded(&page, &QWebEnginePage::loadFinished);
    page.load(url);
    return waitForSignal(loaded) && loaded.first().first().toBool();
}

QString valueOf(QWebEnginePage &page, const QString &script)
{
    // Shared, as an answer can still come after the wait gave up.
    const auto result = std::make_shared<QVariant>();
    const auto isDone = std::make_shared<bool>(false);
    page.runJavaScript(script, QWebEngineScript::MainWorld,
                       [result, isDone](const QVariant &value) {
                           *result = value;
                           *isDone = true;
                       });
    return waitUntil([isDone] { return *isDone; }) ? result->toString() : u"no answer"_s;
}

} // namespace

class EngineIdentityTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        profile = std::make_unique<QWebEngineProfile>(); // keeps nothing
        engineAgent = profile->httpUserAgent();
        plainAgent = plainUserAgent(engineAgent);
        QVERIFY(engineAgent.contains("QtWebEngine/"_L1));
        QVERIFY(!plainAgent.contains("QtWebEngine/"_L1));
        setEngineIdentity(profile.get(), engineAgent, plainAgent, {listed.origin()});
    }
    void init()
    {
        listed.agents.clear();
        other.agents.clear();
    }
    void cleanupTestCase() { profile.reset(); }

    void whichOriginsSeeTheEngine()
    {
        QCOMPARE(originOf(QUrl(u"https://Accounts.Google.com:443/v3/signin?x=1"_s)),
                 u"https://accounts.google.com"_s);
        QCOMPARE(originOf(QUrl(u"http://127.0.0.1:81/"_s)), u"http://127.0.0.1:81"_s);

        const QStringList origins = engineIdentityOrigins();
        QVERIFY(origins.contains(originOf(QUrl(u"https://accounts.google.com/signin"_s))));
        QVERIFY(origins.contains(originOf(QUrl(u"https://accounts.youtube.com/"_s))));
        for (const QString &address :
             {u"http://accounts.google.com/"_s, u"https://mail.google.com/"_s,
              u"https://accounts.google.com.example.com/"_s, u"https://accounts.google.com:444/"_s,
              u"https://claude.ai/"_s})
            QVERIFY2(!origins.contains(originOf(QUrl(address))), qPrintable(address));
    }

    void onlyAListedOriginSeesIt()
    {
        QWebEnginePage page(profile.get());
        const QString frameAgent = u"frames[0].navigator.userAgent"_s;
        QVERIFY(load(page, listed.url(u"/page"_s)));
        QCOMPARE(listed.agents.value(u"/page"_s), engineAgent);
        QCOMPARE(valueOf(page, u"navigator.userAgent"_s), engineAgent);
        QCOMPARE(valueOf(page, u"'Mozilla/' + navigator.appVersion"_s), engineAgent);
        QCOMPARE(valueOf(page, frameAgent), engineAgent);

        QVERIFY(load(page, other.url(u"/page"_s)));
        QCOMPARE(other.agents.value(u"/page"_s), plainAgent);
        QCOMPARE(valueOf(page, u"navigator.userAgent"_s), plainAgent);
        QCOMPARE(valueOf(page, frameAgent), plainAgent);
    }

    // A site sends the user to the sign-in page, which sends them back. The request right after a
    // redirect keeps the user agent of the one before it, so the image shows what later ones send.
    void acrossRedirects()
    {
        QWebEnginePage page(profile.get());
        other.redirectTo = listed.url(u"/page"_s);
        QVERIFY(load(page, other.url(u"/go"_s)));
        QCOMPARE(page.url(), listed.url(u"/page"_s));
        QCOMPARE(other.agents.value(u"/go"_s), plainAgent);
        QCOMPARE(listed.agents.value(u"/image"_s), engineAgent);
        QCOMPARE(valueOf(page, u"navigator.userAgent"_s), engineAgent);

        listed.redirectTo = other.url(u"/page"_s);
        QVERIFY(load(page, listed.url(u"/go"_s)));
        QCOMPARE(page.url(), other.url(u"/page"_s));
        QCOMPARE(listed.agents.value(u"/go"_s), engineAgent);
        QCOMPARE(other.agents.value(u"/image"_s), plainAgent);
        QCOMPARE(valueOf(page, u"navigator.userAgent"_s), plainAgent);
    }

private:
    AgentSite listed;
    AgentSite other;
    std::unique_ptr<QWebEngineProfile> profile;
    QString engineAgent;
    QString plainAgent;
};

int main(int argc, char *argv[])
{
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts); // as the program does
    QApplication application(argc, argv);
    EngineIdentityTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_engineidentity.moc"
