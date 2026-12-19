#pragma once

#include "collector/RequestGuard.h"

#include <QByteArray>
#include <QHostAddress>
#include <QHttpHeaders>
#include <QObject>
#include <QString>
#include <QUrlQuery>

#include <functional>

namespace highraven
{

// What the collector needs of an HTTP server, so that only QtHttpServer knows which one it is.

struct HttpRequest {
    QByteArray method; // "GET"
    QString path;      // decoded, without the query
    QUrlQuery query;
    QHttpHeaders headers;
    QByteArray body;
    QHostAddress from;
    // The client wants to send a larger body than was admitted, so this has none. It is only asked
    // what to answer.
    bool isTooLarge = false;
};

// An answer that stays open: server-sent events. The server owns it. It is there until `closed`,
// and is gone soon after.
class HttpStream : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;

    virtual void write(const QByteArray &data) = 0;
    // The bytes written here that the system has not taken yet: not 0 for long when the client
    // reads too slowly.
    virtual qint64 unsent() const = 0;
    // Ends the answer properly, and closes the connection once everything is sent.
    virtual void end() = 0;
    // Closes the connection at once.
    virtual void abort() = 0;

signals:
    // The client took some of what was unsent.
    void progressed();
    // Once, for whatever reason, also during abort().
    void closed();
};

struct HttpResponse {
    int status = 200;
    QByteArray type; // of the body; empty for no body
    QByteArray body;
    QHttpHeaders headers; // besides the type and the length
    // When set, the answer is a stream, without a body, and this gets it.
    std::function<void(HttpStream *)> stream;
};

class HttpServer : public QObject
{
    Q_OBJECT

public:
    using Handler = std::function<HttpResponse(const HttpRequest &)>;

    // What is asked before a request's body comes.
    struct Admission {
        bool isKnown = false; // it shows a token that is right
        qint64 maxBody = 0;
    };
    using Admit = std::function<Admission(const RequestHead &head, const QHostAddress &from)>;

    using QObject::QObject;

    // Once for each address. Port 0 takes a free one. On failure see errorString().
    virtual bool listen(const QHostAddress &address, quint16 port) = 0;
    virtual quint16 port() const = 0; // of the first address
    virtual QString errorString() const = 0;
    // Takes no new connection any more. The open ones go on.
    virtual void stopListening() = 0;
    // The connections that are still in memory, also if they were closed.
    virtual int connectionCount() const = 0;
};

} // namespace highraven
