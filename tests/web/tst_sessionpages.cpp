// The windows with the pages of sessions, and the web folders that keep the sign-ins, with a small
// web server in this process.
#include "../ui/RealPanels.h"
#include "../ui/UrlSink.h"
#include "platform/core/PrivateFiles.h"
#include "support/Wait.h"
#include "web/PageDialog.h"
#include "web/SessionPage.h"
#include "web/SessionPages.h"
#include "web/WebPage.h"
#include "web/WebProfiles.h"

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QLabel>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QWebEngineProfile>

#include <memory>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;

namespace
{

// Gives a sign-in cookie at /sign-in, says at every other address which one came, and keeps what it
// was asked.
class SmallSite
{
public:
    SmallSite()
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

    QString address(const QString &path = u"/"_s) const
    {
        return u"http://127.0.0.1:%1%2"_s.arg(m_server.serverPort()).arg(path);
    }
    void close() { m_server.close(); }

    QByteArray lastRequest;

private:
    void answer(QTcpSocket *socket, const QByteArray &request)
    {
        const QByteArray path = request.split(' ').value(1);
        QByteArray body = "<title>none</title>";
        QByteArray more;
        if (path != "/favicon.ico")
            lastRequest = request;
        if (path == "/sign-in") {
            more = "Set-Cookie: who=me; Max-Age=86400\r\n";
            body = "<title>signed in</title>";
        } else if (request.contains("who=me")) {
            body = "<title>hello me</title>";
        } else {
            body = "<title>hello stranger</title>";
        }
        socket->write("HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nConnection: close\r\n" + more +
                      "Content-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
        socket->disconnectFromHost();
    }

    QTcpServer m_server;
};

Session sessionAt(const QString &id, const QString &page, const QString &account = {})
{
    Session session;
    session.id = id;
    session.agent = u"claude"_s;
    session.accountId = account;
    session.account = account.isEmpty() ? QString() : u"work"_s;
    session.title = u"Checkout"_s;
    session.open.web = page;
    return session;
}

QStringList foldersIn(const QString &folder)
{
    return QDir(folder).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
}

} // namespace

class SessionPagesTest : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        folder = std::make_unique<QTemporaryDir>();
        panels = std::make_unique<RealPanels>();
        site = std::make_unique<SmallSite>();
        start();
    }
    void cleanup()
    {
        pages.reset();
        site.reset();
        panels.reset();
    }

    void oneWindowForEachSession()
    {
        QVERIFY(panels->data.showsPages());
        const AppPaths paths(folder->path());
        QVERIFY(!QDir(paths.webFolder()).exists()); // nothing before the first page

        emit panels->data.pageWanted(sessionAt(u"claude:1"_s, site->address(), u"a1"_s));
        const QList<SessionPage *> windows = shown();
        QCOMPARE(windows.size(), 1);
        SessionPage *window = windows.first();
        QCOMPARE(window->windowTitle(), u"Checkout"_s); // until the page has one
        QTRY_COMPARE(window->windowTitle(), u"hello stranger"_s);
        QCOMPARE(window->findChild<QLabel *>(u"pageHost"_s)->text(), u"127.0.0.1"_s);
        QCOMPARE(window->findChild<QLabel *>(u"pageAccount"_s)->text(), u"Account: work"_s);
        QVERIFY(site->lastRequest.contains("Chrome/"));
        QVERIFY(!site->lastRequest.contains("QtWebEngine"));

        QCOMPARE(pages->open(sessionAt(u"claude:1"_s, site->address(), u"a1"_s)), window);
        SessionPage *other = pages->open(sessionAt(u"claude:2"_s, site->address(), u"a1"_s));
        QVERIFY(other && other != window);
        QVERIFY(!pages->open(sessionAt(u"claude:3"_s, {})));

        // A closed one is made anew.
        const QPointer<SessionPage> closed = window;
        window->close();
        QTRY_VERIFY(!closed);
        QVERIFY(pages->open(sessionAt(u"claude:1"_s, site->address(), u"a1"_s)));
    }

    // Each account has its folder, readable by its owner only, and is still signed in after a
    // restart of the program.
    void theFolderOfAnAccountKeepsItsSignIn()
    {
        const AppPaths paths(folder->path());
        const QString first = WebProfiles::nameOf(u"claude"_s, u"a1"_s);
        const QString second = WebProfiles::nameOf(u"claude"_s, u"a2"_s);
        QVERIFY(first != second);
        QVERIFY(first != WebProfiles::nameOf(u"codex"_s, u"a1"_s));
        QCOMPARE(WebProfiles::nameOf(u"../.."_s, u"/etc"_s).size(), 32);

        QCOMPARE(titleOf(sessionAt(u"claude:1"_s, site->address(u"/sign-in"_s), u"a1"_s)),
                 u"signed in"_s);
        QCOMPARE(titleOf(sessionAt(u"claude:2"_s, site->address(), u"a1"_s)), u"hello me"_s);
        QCOMPARE(titleOf(sessionAt(u"claude:3"_s, site->address(), u"a2"_s)),
                 u"hello stranger"_s);
        QStringList both{first, second};
        both.sort();
        QCOMPARE(foldersIn(paths.webFolder()), both);
        QVERIFY(isPrivate(paths.webFolder() + u'/' + first));
        QVERIFY(isPrivate(paths.webCacheFolder() + u'/' + first));

        pages.reset();
        start();
        QCOMPARE(titleOf(sessionAt(u"claude:4"_s, site->address(), u"a1"_s)), u"hello me"_s);
        QCOMPARE(titleOf(sessionAt(u"claude:5"_s, site->address(), u"a2"_s)),
                 u"hello stranger"_s);
        // And nothing in the folder that Qt would take by itself.
        const QString qtFolder =
            QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) +
            u"/QtWebEngine"_s;
        QVERIFY2(!QDir(qtFolder + u'/' + first).exists(), qPrintable(qtFolder));
    }

    void whatAPageOpens()
    {
        SessionPage *window = pages->open(sessionAt(u"claude:1"_s, site->address(), {}));
        QTRY_COMPARE(window->windowTitle(), u"hello stranger"_s);
        QVERIFY(!window->findChild<QLabel *>(u"pageAccount"_s)); // it has no name
        UrlSink sink;

        // A sign-in window shares the web folder, and closes itself.
        run(window, u"const w = open('%1', 'x', 'width=300,height=300'); 0"_s.arg(
                        site->address(u"/sign-in"_s)));
        QPointer<PageDialog> dialog;
        QTRY_VERIFY((dialog = window->findChild<PageDialog *>()));
        QTRY_COMPARE(dialog->windowTitle(), u"signed in (127.0.0.1)"_s);
        QCOMPARE(dialog->page()->profile(), window->page()->profile());
        QVERIFY(sink.opened.isEmpty());
        dialog->page()->runJavaScript(u"window.close()"_s);
        QTRY_VERIFY(!dialog);

        // Anything else goes to the browser.
        run(window, u"open('https://example.com/shop', '_blank'); 0"_s);
        QTRY_COMPARE(sink.opened, QUrl(u"https://example.com/shop"_s));
        // But never another program.
        sink.opened.clear();
        run(window, u"open('claude://claude.ai/new', '_blank'); 0"_s);
        run(window, u"location.href = 'claude://claude.ai/new'; 0"_s);
        run(window, u"open('https://example.com/last', '_blank'); 0"_s);
        QTRY_VERIFY(!sink.opened.isEmpty());
        QCOMPARE(sink.opened, QUrl(u"https://example.com/last"_s));
    }

    void aPageThatDoesNotCome()
    {
        const QString address = site->address();
        site->close();
        SessionPage *window = pages->open(sessionAt(u"claude:1"_s, address, {}));
        QTRY_VERIFY(window->findChild<QWidget *>(u"pageFailure"_s));
        QCOMPARE(window->windowTitle(), u"Checkout"_s);
    }

private:
    void start()
    {
        pages = std::make_unique<SessionPages>(AppPaths(folder->path()), panels->data);
    }

    static QList<SessionPage *> shown()
    {
        QList<SessionPage *> windows;
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            if (auto *window = qobject_cast<SessionPage *>(widget); window && window->isVisible())
                windows << window;
        }
        return windows;
    }

    // What the session's page calls itself, once it is there.
    QString titleOf(const Session &session)
    {
        SessionPage *window = pages->open(session);
        if (!window)
            return u"no window"_s;
        if (!waitUntil([window] { return window->windowTitle() != u"Checkout"_s; }))
            return u"no page"_s;
        return window->windowTitle();
    }

    static void run(SessionPage *window, const QString &script)
    {
        bool isDone = false;
        window->page()->runJavaScript(script, [&isDone](const QVariant &) { isDone = true; });
        QVERIFY(waitUntil([&isDone] { return isDone; }));
    }

    std::unique_ptr<QTemporaryDir> folder;
    std::unique_ptr<RealPanels> panels;
    std::unique_ptr<SmallSite> site;
    std::unique_ptr<SessionPages> pages;
};

int main(int argc, char *argv[])
{
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts); // as the program does
    QApplication application(argc, argv);
    SessionPagesTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_sessionpages.moc"
