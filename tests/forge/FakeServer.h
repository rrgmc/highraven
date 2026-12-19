#pragma once

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QTcpServer>

#include <functional>

namespace highraven::testing
{

struct FakeRequest {
    QByteArray method;
    QByteArray path;                       // escaped, as it came
    QByteArray query;                      // likewise
    QHash<QByteArray, QByteArray> headers; // the names in lower case
    QByteArray body;
};

struct FakeReply {
    enum class Way {
        Whole,
        Nothing,    // takes the request and never answers
        Drop,       // closes the connection instead of answering
        DropInside, // closes it in the middle of the body
        Drip        // sends the body a byte at a time, so that it never ends
    };

    int status = 200;
    QByteArray body;
    QList<std::pair<QByteArray, QByteArray>> headers;
    Way way = Way::Whole;
};

// A web server on loopback that answers what a test says, and can behave as badly as a real one.
class FakeServer : public QTcpServer
{
public:
    using Handler = std::function<FakeReply(const FakeRequest &)>;

    explicit FakeServer(Handler handler = {});

    QString address() const; // "http://127.0.0.1:1234"
    void setHandler(Handler handler) { m_handler = std::move(handler); }

private:
    void read(QTcpSocket *socket, QByteArray &received);
    void answer(QTcpSocket *socket, const FakeRequest &request);

    Handler m_handler;
};

} // namespace highraven::testing
