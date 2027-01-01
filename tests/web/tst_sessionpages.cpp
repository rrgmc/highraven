// The tabs with the pages of sessions, and the web folders that keep the sign-ins, with a small
// web server in this process.
#include "../ui/RealPanels.h"
#include "../ui/UrlSink.h"
#include "mirante/dashboard/DashboardTabBar.h"
#include "platform/core/PrivateFiles.h"
#include "support/Wait.h"
#include "ui/MainWindow.h"
#include "ui/dashboard/PageTabs.h"
#include "web/PageDialog.h"
#include "web/SessionPage.h"
#include "web/SessionPages.h"
#include "web/WebPage.h"
#include "web/WebProfiles.h"

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QDirIterator>
#include <QLabel>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QWebEngineProfile>
#include <QWebEngineScriptCollection>

#include <algorithm>
#include <memory>
#include <set>
#include <utility>

#ifndef Q_OS_WIN
#include <sys/stat.h>
#endif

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
    QByteArrayList paths;

private:
    void answer(QTcpSocket *socket, const QByteArray &request)
    {
        const QByteArray path = request.split(' ').value(1);
        QByteArray body = "<title>none</title>";
        QByteArray more;
        if (path != "/favicon.ico") {
            lastRequest = request;
            paths << path;
        }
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
        stop();
        site.reset();
        panels.reset();
        QTRY_VERIFY(folder->remove()); // Chromium may still write its last files
    }

    void oneTabForEachSession()
    {
        QVERIFY(panels->data.showsPages());
        const AppPaths paths(folder->path());
        QVERIFY(!QDir(paths.webFolder()).exists()); // nothing before the first page
        const QString dashboard = window->current();

        emit panels->data.pageWanted(sessionAt(u"claude:1"_s, site->address(), u"a1"_s));
        PageTabs &tabs = window->pageTabs();
        QCOMPARE(tabs.current(), u"claude:1"_s);
        QCOMPARE(window->current(), QString());
        auto *page = qobject_cast<SessionPage *>(tabs.page(u"claude:1"_s));
        QVERIFY(page && page->isVisible());
        const auto *bar = window->findChild<mirante::DashboardTabBar *>();
        QCOMPARE(bar->tabText(1), u"Checkout"_s); // until the page has one
        QTRY_COMPARE(bar->tabText(1), u"hello stranger"_s);
        QCOMPARE(page->findChild<QLabel *>(u"pageHost"_s)->text(), u"127.0.0.1"_s);
        QCOMPARE(page->findChild<QLabel *>(u"pageAccount"_s)->text(), u"Account: work"_s);
        QVERIFY(site->lastRequest.contains("Chrome/"));
        QVERIFY(!site->lastRequest.contains("QtWebEngine"));
        // Which Google's sign-in pages see nevertheless (tst_engineidentity).
        QCOMPARE(page->page()->profile()->scripts()->find(u"highraven-engine-identity"_s).size(),
                 1);

        // The same session goes to its tab.
        window->openDashboard(dashboard);
        QCOMPARE(tabs.current(), QString());
        QCOMPARE(pages->open(sessionAt(u"claude:1"_s, site->address(), u"a1"_s)), page);
        QCOMPARE(tabs.ids().size(), 1);
        QCOMPARE(tabs.current(), u"claude:1"_s);
        SessionPage *other = pages->open(sessionAt(u"claude:2"_s, site->address(), u"a1"_s));
        QVERIFY(other && other != page);
        QVERIFY(!pages->open(sessionAt(u"claude:3"_s, {})));

        // A closed one is made anew.
        const QPointer<SessionPage> closed = page;
        tabs.close(u"claude:1"_s);
        QTRY_VERIFY(!closed);
        QVERIFY(pages->open(sessionAt(u"claude:1"_s, site->address(), u"a1"_s)));
    }

    // The ones looked at last stay loaded. The others keep their tab, and come back where they
    // were.
    void onlySomeStayLoaded()
    {
        PageTabs &tabs = window->pageTabs();
        tabs.setLimits({.loaded = 2, .unloadAfter = std::chrono::milliseconds(0)});
        SessionPage *first = pages->open(sessionAt(u"claude:1"_s, site->address()));
        QTRY_COMPARE(first->windowTitle(), u"hello stranger"_s);
        run(first, u"location.href = '/further'; 0"_s);
        QTRY_COMPARE(first->page()->url().path(), u"/further"_s);
        const SessionPage *second = pages->open(sessionAt(u"claude:2"_s, site->address()));
        QVERIFY(first->isLoaded() && second->isLoaded());
        const SessionPage *third = pages->open(sessionAt(u"claude:3"_s, site->address()));
        QVERIFY(!first->isLoaded() && second->isLoaded() && third->isLoaded());
        QCOMPARE(tabs.ids().size(), 3);
        QCOMPARE(first->windowTitle(), u"hello stranger"_s);

        site->paths.clear();
        QVERIFY(tabs.show(u"claude:1"_s));
        QVERIFY(first->isLoaded() && !second->isLoaded() && third->isLoaded());
        QTRY_VERIFY(site->paths.contains("/further"));

        // A lower limit counts at once, and never for the page in sight.
        tabs.setLimits({.loaded = 1, .unloadAfter = std::chrono::milliseconds(0)});
        QVERIFY(first->isLoaded() && !third->isLoaded());
    }

    void noneStaysLoadedOutOfSight()
    {
        PageTabs &tabs = window->pageTabs();
        tabs.setLimits({.loaded = 5, .unloadAfter = std::chrono::milliseconds(50)});
        const SessionPage *first = pages->open(sessionAt(u"claude:1"_s, site->address()));
        const SessionPage *second = pages->open(sessionAt(u"claude:2"_s, site->address()));
        QVERIFY(tabs.isInSight());
        QVERIFY(first->isLoaded() && second->isLoaded());

        window->showMinimized();
        QTRY_VERIFY(!tabs.isInSight());
        QTRY_VERIFY(!first->isLoaded() && !second->isLoaded());
        window->showNormal();
        QTRY_VERIFY(second->isLoaded()); // the one that is shown
        QVERIFY(!first->isLoaded());

        window->hide();
        QTRY_VERIFY(!second->isLoaded());
        // Opened from another window, it brings the main window back.
        const SessionPage *third = pages->open(sessionAt(u"claude:3"_s, site->address()));
        QVERIFY(window->isVisible());
        QVERIFY(third->isLoaded());

        // Nor while a dashboard is shown.
        const QString dashboard = window->openTabs().first();
        window->openDashboard(dashboard);
        QVERIFY(third->isLoaded());
        QTRY_VERIFY(!third->isLoaded());
        QVERIFY(tabs.show(u"claude:3"_s));
        QVERIFY(third->isLoaded());

        // Never, when the user wants that.
        tabs.setLimits({.loaded = 5, .unloadAfter = std::chrono::milliseconds(0)});
        window->hide();
        QVERIFY(staysFalse([third] { return !third->isLoaded(); }, std::chrono::milliseconds(300)));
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
        QCOMPARE(titleOf(sessionAt(u"claude:3"_s, site->address(), u"a2"_s)), u"hello stranger"_s);
        QStringList both{first, second};
        both.sort();
        QCOMPARE(foldersIn(paths.webFolder()), both);
        QVERIFY(isPrivate(paths.webFolder() + u'/' + first));
        QVERIFY(isPrivate(paths.webCacheFolder() + u'/' + first));

        stop();
        QVERIFY(waitUntil([&] { return isLeftAlone(paths.webFolder() + u'/' + first); }));
        start();
        QCOMPARE(titleOf(sessionAt(u"claude:4"_s, site->address(), u"a1"_s)), u"hello me"_s);
        QCOMPARE(titleOf(sessionAt(u"claude:5"_s, site->address(), u"a2"_s)), u"hello stranger"_s);
        // And nothing in the folder that Qt would take by itself.
        const QString qtFolder =
            QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) +
            u"/QtWebEngine"_s;
        QVERIFY2(!QDir(qtFolder + u'/' + first).exists(), qPrintable(qtFolder));
    }

    void whatAPageOpens()
    {
        SessionPage *page = pages->open(sessionAt(u"claude:1"_s, site->address(), {}));
        QTRY_COMPARE(page->windowTitle(), u"hello stranger"_s);
        QVERIFY(!page->findChild<QLabel *>(u"pageAccount"_s)); // it has no name
        UrlSink sink;

        // A sign-in window shares the web folder, and closes itself.
        run(page, u"const w = open('%1', 'x', 'width=300,height=300'); 0"_s.arg(
                      site->address(u"/sign-in"_s)));
        QPointer<PageDialog> dialog;
        QTRY_VERIFY((dialog = window->findChild<PageDialog *>()));
        QTRY_COMPARE(dialog->windowTitle(), u"127.0.0.1: signed in"_s);
        QCOMPARE(dialog->findChild<QLabel *>(u"pageHost"_s)->text(), u"127.0.0.1"_s);
        QCOMPARE(dialog->page()->profile(), page->page()->profile());
        QVERIFY(sink.opened.isEmpty());
        dialog->page()->runJavaScript(u"window.close()"_s);
        QTRY_VERIFY(!dialog);

        // Anything else goes to the browser.
        run(page, u"open('https://example.com/shop', '_blank'); 0"_s);
        QTRY_COMPARE(sink.opened, QUrl(u"https://example.com/shop"_s));
        // But never another program.
        sink.opened.clear();
        run(page, u"open('claude://claude.ai/new', '_blank'); 0"_s);
        run(page, u"location.href = 'claude://claude.ai/new'; 0"_s);
        run(page, u"open('https://example.com/last', '_blank'); 0"_s);
        QTRY_VERIFY(!sink.opened.isEmpty());
        QCOMPARE(sink.opened, QUrl(u"https://example.com/last"_s));
    }

    // Some letters of other alphabets look like Latin ones.
    void aHostThatLooksLikeAnother()
    {
        QCOMPARE(shownHost(QUrl(u"https://cl\u0430ude.com/code"_s)), u"xn--clude-5ve.com"_s);
        QCOMPARE(shownHost(QUrl(u"https://xn--clude-5ve.com/code"_s)), u"xn--clude-5ve.com"_s);
        QCOMPARE(shownHost(QUrl(u"https://Claude.ai:443/code"_s)), u"claude.ai"_s);
    }

    // Qt WebEngine would take Google Chrome's module for copy-protected video, and macOS tells the
    // user that the program looked into another app's folder. It says something only where Chrome
    // is installed.
    void chromesVideoModuleIsNotUsed()
    {
#ifndef Q_OS_MACOS
        QSKIP("only macOS guards the folders of other apps");
#endif
        SessionPage *page = pages->open(sessionAt(u"claude:1"_s, site->address(), {}));
        QTRY_COMPARE(page->windowTitle(), u"hello stranger"_s);
        run(page, uR"(navigator.requestMediaKeySystemAccess('com.widevine.alpha',
                          [{videoCapabilities: [{contentType: 'video/webm; codecs="vp8"'}]}])
                          .then(() => document.title = 'module',
                                error => document.title = error.name); 0)"_s);
        QTRY_VERIFY(page->windowTitle() != u"hello stranger"_s);
        QCOMPARE(page->windowTitle(), u"NotSupportedError"_s);
    }

    void aPageThatDoesNotCome()
    {
        const QString address = site->address();
        site->close();
        SessionPage *page = pages->open(sessionAt(u"claude:1"_s, address, {}));
        QTRY_VERIFY(page->findChild<QWidget *>(u"pageFailure"_s));
        QCOMPARE(page->windowTitle(), u"Checkout"_s);
    }

private:
    void start()
    {
        const AppPaths paths(folder->path());
        window = std::make_unique<MainWindow>(paths, panels->registry, &panels->data);
        window->start();
        QVERIFY(waitForWindowExposed(window.get()));
        pages = std::make_unique<SessionPages>(paths, panels->data, window->pageTabs());
    }
    void stop()
    {
        pages.reset();
        window.reset();
    }
    // Chromium writes the cookies in a thread of its own, also after its profile is gone, and
    // mostly only when it closes the file. A new profile that comes before has no sign-in, and does
    // not look again. The end of a program closes the file.
    static bool isLeftAlone(const QString &folder)
    {
#ifdef Q_OS_WIN
        // Which Windows refuses while a file in it is open.
        const QString aside = folder + u"-aside"_s;
        return QDir().rename(folder, aside) && QDir().rename(aside, folder);
#else
        std::set<std::pair<dev_t, ino_t>> files;
        QDirIterator inside(folder, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
        while (inside.hasNext()) {
            struct stat file{};
            if (stat(QFile::encodeName(inside.next()).constData(), &file) == 0)
                files.emplace(file.st_dev, file.st_ino);
        }
        // Which are open in this process, where Chromium keeps the cookies.
        const QStringList open = QDir(u"/dev/fd"_s).entryList(QDir::AllEntries | QDir::System);
        return std::ranges::none_of(open, [&files](const QString &descriptor) {
            struct stat file{};
            return fstat(descriptor.toInt(), &file) == 0 &&
                   files.contains({file.st_dev, file.st_ino});
        });
#endif
    }

    // What the session's page calls itself, once it is there.
    QString titleOf(const Session &session)
    {
        const SessionPage *page = pages->open(session);
        if (!page)
            return u"no tab"_s;
        if (!waitUntil([page] { return page->windowTitle() != u"Checkout"_s; }))
            return u"no page"_s;
        return page->windowTitle();
    }

    static void run(SessionPage *page, const QString &script)
    {
        bool isDone = false;
        page->page()->runJavaScript(script, [&isDone](const QVariant &) { isDone = true; });
        QVERIFY(waitUntil([&isDone] { return isDone; }));
    }

    std::unique_ptr<QTemporaryDir> folder;
    std::unique_ptr<RealPanels> panels;
    std::unique_ptr<SmallSite> site;
    std::unique_ptr<MainWindow> window;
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
