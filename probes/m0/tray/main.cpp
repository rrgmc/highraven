// M0 tray probe. It stands for both the tray app (icon, menu, notices) and the UI (the window a click opens).
//   m0-tray                    icon, menu and window        m0-tray --headless   no GUI at all
//   m0-tray --open <file>      a click opens the file in its own app, not the window here
//   m0-tray --headless --nsapp   macOS: headless, but with an NSApplication
//   m0-tray --send 3           asks the running one for three notices
//   m0-tray highraven-m0:session/<id>   what a click starts on Windows: hands over to the running one
// Everything is logged to ~/.highraven-m0/tray.log.
#include "TrayIcon.h"
#include "notify.h"

#include <QtNetwork>
#include <QtWidgets>

static void say(const QString &s) {
    QDir::home().mkpath(".highraven-m0");
    QFile f(QDir::home().filePath(".highraven-m0/tray.log"));
    if (f.open(QIODevice::Append))
        f.write((QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss.zzz ") + QString::number(QCoreApplication::applicationPid()) + ' ' + s + '\n').toUtf8());
}

int main(int argc, char **argv) {
    bool headless = false;
    for (int i = 1; i < argc; ++i)
        headless |= !qstrcmp(argv[i], "--headless");
#ifdef Q_OS_MACOS
    if (headless) // the notification framework needs the system's run loop, which a program without a GUI does not use
        qputenv("QT_EVENT_DISPATCHER_CORE_FOUNDATION", "1");
#endif
    std::unique_ptr<QCoreApplication> app(headless ? new QCoreApplication(argc, argv) : new QApplication(argc, argv));
    const QString name = "highraven-m0-tray";
    const QStringList args = app->arguments().mid(1);

    QLocalSocket other;
    other.connectToServer(name);
    if (other.waitForConnected(500)) {
        QByteArray message = "window";
        for (const QString &a : args)
            if (a.startsWith("highraven-m0:session/"))
                message = "open " + a.section('/', 1).toUtf8();
        if (const auto i = args.indexOf("--send"); i >= 0)
            message = "send " + args.value(i + 1, "3").toUtf8();
        if (args.contains("--quit"))
            message = "quit";
        other.waitForReadyRead(1000); // the running one says its process ID first
        allowForeground(other.readLine().trimmed().toLongLong());
        say("handing over: " + message);
        other.write(message + '\n');
        other.waitForBytesWritten(1000);
        other.waitForDisconnected(2000);
        return 0;
    }
    if (args.contains("--quit"))
        return 0;

    QLabel *window = nullptr;
    const auto o = args.indexOf("--open");
    const QString file = o >= 0 ? args.value(o + 1) : QString();
#ifdef Q_OS_MACOS
    if (headless && args.contains("--nsapp"))
        makeAccessoryApp();
#endif
    const auto open = [&](const QString &session) {
        if (!headless && !file.isEmpty())
            return say("session " + session + ", opening the file: " + (QDesktopServices::openUrl(QUrl::fromLocalFile(file)) ? "accepted" : "failed"));
        if (!window)
            return say("click on " + session + ", and no window here: a headless Reporter would start the UI");
        window->setText("Session " + session);
        window->show();
        window->setWindowState(window->windowState() & ~Qt::WindowMinimized);
        window->raise();
        window->activateWindow();
        QTimer::singleShot(700, window, [=] { say("opened session " + session + ", window in front: " + (window->isActiveWindow() ? "yes" : "no")); });
    };

    auto notifier = makeNotifier();
    notifier->log = say;
    notifier->clicked = [&](const QString &s) { say("click came to this process: " + s); open(s); };
    int next = 0;
    const auto send = [&](int n) {
        for (int i = 0; i < n; ++i) {
            const QString id = QString("test-%1").arg(++next);
            say("notice for session " + id + " (notifications " + notifier->status() + ")");
            notifier->show(id, "Session " + id + " needs input", "Click me: the window must say \"Session " + id + "\".");
        }
    };

    QLocalServer server;
    QLocalServer::removeServer(name);
    server.listen(name);
    QObject::connect(&server, &QLocalServer::newConnection, app.get(), [&] {
        QLocalSocket *s = server.nextPendingConnection();
        s->write(QByteArray::number(QCoreApplication::applicationPid()) + '\n');
        QObject::connect(s, &QLocalSocket::readyRead, s, [&, s] {
            const QString m = QString::fromUtf8(s->readLine()).trimmed();
            say("asked: " + m);
            if (m.startsWith("open ")) open(m.mid(5));
            else if (m.startsWith("send ")) send(m.mid(5).toInt());
            else if (m == "quit") QCoreApplication::quit();
            else if (window) window->show();
            s->disconnectFromServer();
        });
        QObject::connect(s, &QLocalSocket::disconnected, s, &QObject::deleteLater);
    });

    std::unique_ptr<QLabel> label;
    std::unique_ptr<QMenu> menu;
    std::unique_ptr<TrayIcon> tray;
    QTimer refresh;
    if (!headless) {
        QApplication::setQuitOnLastWindowClosed(false);
        label = std::make_unique<QLabel>("No session");
        window = label.get();
        window->setWindowTitle("High Raven M0");
        window->setAlignment(Qt::AlignCenter);
        window->setFont(QFont(window->font().family(), 24));
        window->resize(480, 200);
        QPixmap pix(64, 64);
        pix.fill(Qt::transparent);
        QPainter p(&pix);
        p.setRenderHint(QPainter::Antialiasing);
        p.setBrush(QColor("#4a7bd0"));
        p.setPen(Qt::NoPen);
        p.drawEllipse(4, 4, 56, 56);
        p.end();
        menu = std::make_unique<QMenu>();
        QAction *status = menu->addAction("");
        status->setEnabled(false);
        // The native macOS menu is rebuilt from the actions and sends no aboutToShow.
        QObject::connect(&refresh, &QTimer::timeout, menu.get(), [&, status] { status->setText("Notifications: " + notifier->status()); });
        refresh.start(1000);
        menu->addAction("Show three notifications", [&] { send(3); });
        menu->addAction("Open the window", [&] { window->show(); window->raise(); window->activateWindow(); });
        menu->addAction("Quit", [&] { QCoreApplication::quit(); });
        tray = std::make_unique<TrayIcon>(QIcon(pix), "High Raven M0", menu.get());
        QObject::connect(tray.get(), &TrayIcon::triggered, window, [] { say("icon clicked"); });
    }
    say(QString("started, Qt %1 on %2, %3, tray available: %4, notifications %5")
            .arg(qVersion(), QSysInfo::prettyProductName(), headless ? QString("headless") : QGuiApplication::platformName())
            .arg(!headless && TrayIcon::isAvailable()).arg(notifier->status()));
    return app->exec();
}
