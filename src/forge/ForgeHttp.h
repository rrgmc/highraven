#pragma once

#include <QByteArray>
#include <QHttpHeaders>
#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QString>

#include <chrono>

namespace highraven
{

// The limits of one call to a forge, which can take several requests.
struct ForgeLimits {
    std::chrono::milliseconds request = std::chrono::seconds(30);
    std::chrono::milliseconds call = std::chrono::seconds(60);
    qint64 bytes = 8 * 1024 * 1024; // of one answer
};

// The requests of one call, one after the other. Each waits for its answer, so it belongs to a
// thread of its own (ForgeCalls). Asking that thread to stop ends the wait at once.
class ForgeHttp
{
public:
    struct Answer {
        int status = 0; // 0 when no whole answer came: see `error`
        QHttpHeaders headers;
        QByteArray body;
        QString error;
    };

    explicit ForgeHttp(const ForgeLimits &limits = {});

    Answer get(QNetworkRequest request);
    Answer post(QNetworkRequest request, const QByteArray &body);

    // Whether the time of the whole call is over, or the thread is to stop.
    bool isOver() const;

private:
    Answer send(QNetworkRequest &request, const QByteArray &method, const QByteArray &body);

    const ForgeLimits m_limits;
    const std::chrono::steady_clock::time_point m_end;
    QNetworkAccessManager m_network;
};

// A header as a whole number, which is not negative.
std::optional<qint64> numberIn(const QHttpHeaders &headers, QAnyStringView name);

} // namespace highraven
