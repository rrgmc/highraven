// M0: follows the stream as the UI would, with QNetworkAccessManager, trusting only one key.
//   m0-client --url https://host:47641/stream --fingerprint <sha256 of the public key, hex>
//             [--clients n] [--churn n] [--minutes m]
#include <QtCore>
#include <QtNetwork>

struct Follower : QObject {
    QNetworkAccessManager net; // one each: a manager opens at most six connections to a host
    QUrl url;
    QByteArray fingerprint, buffer;
    QPointer<QNetworkReply> reply;
    QElapsedTimer silent;
    qint64 lastSeq = -1;
    bool counted = false;
    static inline int connects = 0, ends = 0, refused = 0, resets = 0, missed = 0, silences = 0;
    static inline qint64 events = 0, comments = 0, worst = 0;
    static inline QString lastError;

    static bool trusted(const QSslCertificate &c, const QByteArray &want) {
        return !c.isNull() && QCryptographicHash::hash(c.publicKey().toDer(), QCryptographicHash::Sha256).toHex() == want;
    }
    void open() {
        QNetworkRequest req(url);
        req.setAttribute(QNetworkRequest::Http2AllowedAttribute, false);
        req.setRawHeader("Accept", "text/event-stream");
        buffer.clear();
        lastSeq = -1;
        silent.start();
        reply = net.get(req);
        QNetworkReply *r = reply;
        connect(r, &QNetworkReply::sslErrors, this, [this, r](const QList<QSslError> &errors) {
            if (trusted(r->sslConfiguration().peerCertificate(), fingerprint))
                r->ignoreSslErrors(errors); // self-signed, and the key is the one we paired with
        });
        connect(r, &QNetworkReply::encrypted, this, [this, r] { // also when an authority vouches for it
            if (!trusted(r->sslConfiguration().peerCertificate(), fingerprint)) {
                ++refused;
                r->abort();
            }
        });
        connect(r, &QNetworkReply::readyRead, this, [this, r] { take(r->readAll()); });
        connect(r, &QNetworkReply::finished, this, [this, r] {
            ++ends;
            if (r->error() != QNetworkReply::NoError)
                lastError = r->errorString();
            if (r->error() == QNetworkReply::SslHandshakeFailedError)
                ++refused;
            r->deleteLater();
            QTimer::singleShot(1000, this, [this] { open(); });
        });
        ++connects;
    }
    void take(const QByteArray &data) {
        silent.restart();
        buffer += data;
        for (qsizetype end; (end = buffer.indexOf("\n\n")) >= 0; buffer.remove(0, end + 2)) {
            const QByteArray e = buffer.left(end);
            if (e.startsWith(':')) {
                ++comments;
            } else if (e.startsWith("event: reset")) {
                ++resets;
            } else if (e.startsWith("event: session")) {
                const QJsonObject o = QJsonDocument::fromJson(e.mid(e.indexOf("data: ") + 6)).object();
                const qint64 seq = o["seq"].toInteger();
                if (lastSeq >= 0)
                    missed += int(seq - lastSeq - 1);
                lastSeq = seq;
                ++events;
                worst = qMax(worst, QDateTime::currentMSecsSinceEpoch() - o["t"].toInteger());
            }
        }
    }
};

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    QCommandLineParser p;
    p.addOptions({{"url", "", "u"}, {"fingerprint", "", "hex"}, {"clients", "", "n", "1"}, {"churn", "", "n", "0"}, {"minutes", "", "m", "0"}, {"every", "", "s", "60"}});
    p.process(app);
    std::vector<std::unique_ptr<Follower>> all;
    for (int i = 0; i < p.value("clients").toInt(); ++i) {
        auto f = std::make_unique<Follower>();
        f->url = QUrl(p.value("url"));
        f->fingerprint = p.value("fingerprint").toLatin1();
        f->open();
        all.push_back(std::move(f));
    }
    const auto status = [&] {
        using F = Follower;
        QTextStream(stdout) << QDateTime::currentDateTimeUtc().toString("HH:mm:ss ")
                            << QString("connects=%1 ends=%2 refused=%3 resets=%4 events=%5 comments=%6 missed=%7 silences=%8 worst_ms=%9 last_error=\"%10\"")
                                   .arg(F::connects).arg(F::ends).arg(F::refused).arg(F::resets).arg(F::events).arg(F::comments)
                                   .arg(F::missed).arg(F::silences).arg(F::worst).arg(F::lastError)
                            << Qt::endl;
        F::worst = 0;
    };
    QTimer report, watch, churn;
    QObject::connect(&report, &QTimer::timeout, &app, status);
    report.start(p.value("every").toInt() * 1000);
    QObject::connect(&watch, &QTimer::timeout, &app, [&] {
        for (auto &f : all)
            if (f->reply && f->silent.elapsed() > 60000) {
                ++Follower::silences;
                f->reply->abort();
            }
    });
    watch.start(5000);
    const int n = p.value("churn").toInt(); // the first n followers close now and then
    QObject::connect(&churn, &QTimer::timeout, &app, [&] {
        auto &f = all[size_t(QRandomGenerator::global()->bounded(n))];
        if (f->reply)
            f->reply->abort();
    });
    if (n)
        churn.start(5000);
    if (const int m = p.value("minutes").toInt())
        QTimer::singleShot(m * 60000, &app, [&] { status(); app.quit(); });
    return app.exec();
}
