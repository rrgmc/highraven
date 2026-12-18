// M0: server-sent events over HTTPS on Qt's HTTP server.
//   m0-stream --cert c.pem --key k.pem [--port 47641] [--bytes 1000] [--every-ms 2000] [--net-timeout s]
//   GET /healthz, GET /stats, GET /stream, GET /stream?quiet=1 (only the 25 s comments)
#include <QtCore>
#include <QtHttpServer>
#include <QtNetwork>

#include <csignal>
#include <memory>
#ifdef Q_OS_WIN
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#endif

static volatile std::sig_atomic_t stopping = 0;

// QHttpServerResponder says neither that its client left nor how much is unsent, so keep the sockets.
class Server : public QSslServer {
public:
    QHash<QString, QPointer<QSslSocket>> sockets;
    int accepted = 0;
    QTcpSocket *nextPendingConnection() override {
        QTcpSocket *s = QSslServer::nextPendingConnection();
        if (auto *ssl = qobject_cast<QSslSocket *>(s)) {
            ++accepted;
            const QString k = key(s->peerAddress(), s->peerPort());
            sockets[k] = ssl;
            connect(s, &QObject::destroyed, this, [this, k] { sockets.remove(k); });
        }
        return s;
    }
    static QString key(const QHostAddress &a, quint16 port) { return a.toString() + '|' + QString::number(port); }
};

struct Client {
    int id = 0;
    bool quiet = false, dirty = false;
    QHttpServerResponder responder;
    QPointer<QSslSocket> socket;
    qint64 progress = 0, written = 0; // ms: last time the client took data, last write
    explicit Client(QHttpServerResponder &&r) : responder(std::move(r)) {}
    qint64 unsent() const { return socket ? socket->bytesToWrite() + socket->encryptedBytesToWrite() : 0; }
};

static void setNetTimeout(QSslSocket *s, int seconds) {
    // How long sent data may stay unacknowledged before the system ends the connection.
#if defined(Q_OS_WIN)
    DWORD v = DWORD(seconds);
    setsockopt(SOCKET(s->socketDescriptor()), IPPROTO_TCP, TCP_MAXRT, reinterpret_cast<const char *>(&v), sizeof v);
#elif defined(TCP_USER_TIMEOUT)
    unsigned v = unsigned(seconds) * 1000;
    setsockopt(int(s->socketDescriptor()), IPPROTO_TCP, TCP_USER_TIMEOUT, &v, sizeof v);
#elif defined(TCP_RXT_CONNDROPTIME)
    int v = seconds;
    setsockopt(int(s->socketDescriptor()), IPPROTO_TCP, TCP_RXT_CONNDROPTIME, &v, sizeof v);
#endif
}

static double rssMb() {
#ifdef Q_OS_LINUX
    QFile f("/proc/self/statm");
    if (f.open(QIODevice::ReadOnly))
        return f.readAll().split(' ').value(1).toDouble() * 4096 / 1e6;
#endif
    return 0;
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    QCommandLineParser p;
    p.addOptions({{"cert", "", "f"}, {"key", "", "f"}, {"port", "", "n", "47641"}, {"bytes", "", "n", "1000"},
                  {"every-ms", "", "n", "2000"}, {"net-timeout", "", "s", "0"}, {"report-ms", "", "ms", "60000"}, {"cleanup", "", "none|delete", "delete"}});
    p.process(app);
    const auto say = [](const QString &s) {
        QTextStream(stdout) << QDateTime::currentDateTimeUtc().toString("HH:mm:ss.zzz ") << s << Qt::endl;
    };
    const auto read = [](const QString &name) {
        QFile f(name);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    };
    QElapsedTimer clock;
    clock.start();

    QHttpServer http;
    auto tcp = std::make_unique<Server>();
    Server *server = tcp.get();
    QSslConfiguration conf = QSslConfiguration::defaultConfiguration();
    conf.setLocalCertificate(QSslCertificate(read(p.value("cert"))));
    QSslKey key(read(p.value("key")), QSsl::Ec);
    if (key.isNull())
        key = QSslKey(read(p.value("key")), QSsl::Rsa);
    conf.setPrivateKey(key);
    server->setSslConfiguration(conf);

    QObject::connect(server, &QSslServer::errorOccurred, &app,
                     [&](QSslSocket *s, QAbstractSocket::SocketError) { say("TLS error: " + s->errorString()); });

    std::vector<std::unique_ptr<Client>> clients;
    int nextId = 1, left = 0, slow = 0;
    quint64 seq = 0;
    const int netTimeout = p.value("net-timeout").toInt();

    const auto write = [&](Client &c, const QByteArray &data) {
        c.responder.writeChunk(data);
        c.written = clock.elapsed();
    };
    const auto event = [&] {
        QByteArray e = "event: session\ndata: {\"seq\":" + QByteArray::number(seq) +
                       ",\"t\":" + QByteArray::number(QDateTime::currentMSecsSinceEpoch()) + ",\"pad\":\"";
        return e + QByteArray(p.value("bytes").toInt(), 'x') + "\"}\n\n";
    };

    http.route("/healthz", [] { return "ok"; });
    http.route("/stats", [&] {
        return QJsonObject{{"clients", int(clients.size())}, {"sockets", int(server->sockets.size())}, {"accepted", server->accepted},
                           {"left", left}, {"slow_dropped", slow}, {"seq", qint64(seq)}, {"rss_mb", rssMb()}};
    });
    http.route("/stream", [&](const QHttpServerRequest &req, QHttpServerResponder &responder) {
        auto c = std::make_unique<Client>(std::move(responder));
        c->id = nextId++;
        c->quiet = req.query().hasQueryItem("quiet");
        c->socket = server->sockets.value(Server::key(req.remoteAddress(), req.remotePort()));
        c->progress = clock.elapsed();
        if (!c->socket) {
            say("no socket found for a client");
            c->responder.write(QHttpServerResponder::StatusCode::InternalServerError);
            return;
        }
        if (netTimeout)
            setNetTimeout(c->socket, netTimeout);
        QObject::connect(c->socket, &QSslSocket::encryptedBytesWritten, c->socket,
                         [&clock, raw = c.get(), &clients] {
                             for (auto &k : clients)
                                 if (k.get() == raw)
                                     raw->progress = clock.elapsed();
                         });
        const int id = c->id;
        const bool cleanup = p.value("cleanup") == "delete";
        QObject::connect(c->socket, &QAbstractSocket::disconnected, &app, [&, id, cleanup, s = c->socket] {
            const auto n = std::erase_if(clients, [id](const auto &k) { return k->id == id; });
            if (n) {
                ++left;
                say(QString("client %1 left, %2 remain").arg(id).arg(clients.size()));
            }
            if (cleanup && s) // Qt keeps the socket of a stream whose client left
                s->deleteLater();
        });
        c->responder.writeBeginChunked("text/event-stream");
        write(*c, "event: reset\ndata: {}\n\n");
        clients.push_back(std::move(c));
        say(QString("client %1 connected, %2 now").arg(id).arg(clients.size()));
    });

    QTimer changes;
    QObject::connect(&changes, &QTimer::timeout, &app, [&] {
        ++seq;
        for (auto &c : clients)
            c->dirty = !c->quiet;
    });
    changes.start(p.value("every-ms").toInt());

    QTimer tick;
    QObject::connect(&tick, &QTimer::timeout, &app, [&] {
        const qint64 now = clock.elapsed();
        if (stopping) {
            tick.stop();
            changes.stop();
            say(QString("stopping, ending %1 streams").arg(clients.size()));
            for (auto &c : clients)
                c->responder.writeEndChunked("event: bye\ndata: {}\n\n");
            QTimer::singleShot(500, &app, [&] { app.exit(0); });
            return;
        }
        QList<QPointer<QSslSocket>> drop;
        for (auto &c : clients) {
            const qint64 unsent = c->unsent();
            if (unsent == 0) {
                c->progress = now;
                if (c->dirty) { // changes fold while a client is behind
                    c->dirty = false;
                    write(*c, event());
                } else if (now - c->written >= 25000) {
                    write(*c, ": still here\n\n");
                }
            } else if (now - c->progress >= 10000) {
                ++slow;
                say(QString("client %1 took nothing for 10 s with %2 bytes unsent: dropped").arg(c->id).arg(unsent));
                drop << c->socket;
            }
        }
        for (const auto &s : drop)
            if (s)
                s->abort();
    });
    tick.start(250);

    QTimer report;
    QObject::connect(&report, &QTimer::timeout, &app, [&] {
        say(QString("status clients=%1 sockets=%2 accepted=%3 left=%4 slow=%5 seq=%6 rss=%7MB")
                .arg(clients.size()).arg(server->sockets.size()).arg(server->accepted).arg(left).arg(slow).arg(seq).arg(rssMb(), 0, 'f', 1));
    });
    report.start(p.value("report-ms").toInt());

    std::signal(SIGTERM, [](int) { stopping = 1; });
    std::signal(SIGINT, [](int) { stopping = 1; });
    if (!server->listen(QHostAddress::Any, quint16(p.value("port").toInt())) || !http.bind(server)) {
        say("cannot listen: " + server->errorString());
        return 1;
    }
    tcp.release(); // the HTTP server owns it now
    say(QString("Qt %1, %2, listening").arg(qVersion(), QSslSocket::sslLibraryVersionString()));
    const int code = app.exec();
    say(QString("exit %1").arg(code));
    clients.clear();
    return code;
}
