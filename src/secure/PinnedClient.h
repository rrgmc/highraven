#pragma once

#include "platform/core/SteadyClock.h"
#include "secure/Fingerprint.h"

#include <QElapsedTimer>
#include <QHostAddress>
#include <QHttpHeaders>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QObject>
#include <QTimer>

#include <chrono>
#include <functional>
#include <optional>

namespace highraven
{

// How a request to a collector ended.
struct PinnedAnswer {
    enum class Result {
        Answered,    // see `status`: an HTTP error is an answer too
        WrongServer, // another key than the expected one, or no TLS: it was sent nothing
        Unreachable, // no connection, or it broke before the end of the answer
        TimedOut,    // also when the server ended it half-way and Qt did not notice
        TooLarge,    // more than the limit
        Aborted      // by abort(), or because the client went away
    };
    Result result = Result::Unreachable;
    int status = 0;
    QHttpHeaders headers;
    QByteArray body; // empty for a stream
    QString error;   // what went wrong, for a log

    // The body as a JSON object; nothing when it is not one.
    std::optional<QJsonObject> json() const;
};

// One request of a PinnedClient, which owns it. It deletes itself after finished().
class PinnedReply : public QObject
{
    Q_OBJECT

public:
    // Ends it now: finished() comes before this returns, unless it had already.
    void abort();

signals:
    // For a stream: the status and the headers are there.
    void opened(int status, const QHttpHeaders &headers);
    // For a stream: the next part of the body, cut anywhere.
    void received(const QByteArray &data);
    // Once, and last.
    void finished(const highraven::PinnedAnswer &answer);

private:
    friend class PinnedClient;
    enum class Kind { Whole, Stream };

    // Sends the request to that host, which is the one asked for or one of its addresses.
    using Ask = std::function<QNetworkReply *(const QString &host)>;

    PinnedReply(Kind kind, std::chrono::milliseconds limit, qint64 maxBody, QObject *parent);
    void start(const QString &host, Ask ask);
    void askAt(const QString &host);
    bool askAtNextAddress();
    void read();
    void finish();
    void end(PinnedAnswer::Result reason, const QString &error);

    QNetworkReply *m_reply = nullptr;
    QElapsedTimer m_started; // how fast the system is, so never a test's time
    std::optional<SteadyClock::time_point> m_heard; // when the last part of a stream came
    QString m_host;
    Ask m_ask;
    QList<QHostAddress> m_addresses; // of the host, not tried yet
    bool m_lookedUp = false;
    bool m_encrypted = false; // so something may have been sent
    Kind m_kind;
    qint64 m_maxBody;
    QTimer m_limit;
    PinnedAnswer m_answer;
    bool m_opened = false;
    bool m_decided = false; // m_answer.result is why it was ended from here
    bool m_finished = false;
};

// Speaks HTTPS to one collector, which is known by its key and by nothing else. The address may
// change: whoever answers there must have that key. What the system thinks of the certificate is
// never asked, as nobody but the collector itself has signed it.
//
// Nothing of a request, not even its path, leaves before the key is checked. No proxy, cookie,
// cache or redirect is used. Needs a thread with an event loop, and useSystemTls() first.
class PinnedClient : public QObject
{
    Q_OBJECT

public:
    struct TrustFirst {
    };

    // Only a server with this key. A null fingerprint accepts none.
    explicit PinnedClient(const Fingerprint &expected, QObject *parent = nullptr);
    // For pairing with an address that says nothing of its key: takes the first key it meets, keeps
    // to it from then on, and only reports it in server(). Such a client never sends a token.
    explicit PinnedClient(TrustFirst, QObject *parent = nullptr);
    // Ends what is running with Aborted.
    ~PinnedClient() override;

    // Nothing that is running tells `receiver` any more. For the destructor of an object that owns
    // the client: it would hear of the end when parts of it are gone already.
    void stopTelling(const QObject *receiver);

    // The host may be a name or an address. For the requests from now on.
    void setAddress(const QString &host, quint16 port);
    QString host() const { return m_host; }
    quint16 port() const { return m_port; }
    // Sent as "Authorization: Bearer <token>"; empty for none.
    void setToken(const QByteArray &token);
    // Sent with every request, such as the protocol's version.
    void setHeader(const QByteArray &name, const QByteArray &value);

    // The key of the last server that passed the check: the expected one, or the one that was met
    // first. Null before that.
    const Fingerprint &server() const { return m_server; }
    // The key of the last server that was refused, for a message. Null when none was.
    const Fingerprint &refused() const { return m_refused; }

    // Asks for the whole answer within `limit`, connecting included. `path` starts with a slash,
    // is already encoded, and may have a query. An empty `body` sends none.
    PinnedReply *send(const QByteArray &method, const QByteArray &path,
                      const QJsonObject &body = {},
                      std::chrono::milliseconds limit = std::chrono::seconds(10),
                      qint64 maxBody = 64 * 1024 * 1024);
    // Follows an answer that does not end. It is ended when nothing comes for `silence`, the
    // connection and the first byte included.
    PinnedReply *follow(const QByteArray &path, const QHttpHeaders &headers = {},
                        std::chrono::milliseconds silence = std::chrono::seconds(60));
    // Whether a stream that follow() gave is open, and something came on it within this time.
    bool hasLiveStream(std::chrono::milliseconds within) const;

private:
    PinnedClient(const Fingerprint &expected, bool trustFirst, QObject *parent);
    QNetworkRequest request(const QByteArray &path) const;
    PinnedReply *watch(const QNetworkRequest &what,
                       std::function<QNetworkReply *(const QNetworkRequest &)> send,
                       PinnedReply::Kind kind, std::chrono::milliseconds limit, qint64 maxBody);
    bool isRight(const QNetworkReply &reply);

    QNetworkAccessManager m_network;
    const bool m_trustFirst;
    Fingerprint m_expected;
    Fingerprint m_server;
    Fingerprint m_refused;
    QString m_host;
    quint16 m_port = 0;
    QByteArray m_token;
    QHttpHeaders m_headers;
};

} // namespace highraven
