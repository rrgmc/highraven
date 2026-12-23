#pragma once

#include <QByteArray>
#include <QHostInfo>
#include <QHttpHeaders>
#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QString>

#include <chrono>
#include <functional>

namespace highraven
{

// The limits of one call to a forge, which can take several requests.
struct ForgeLimits {
    std::chrono::milliseconds request = std::chrono::seconds(30);
    std::chrono::milliseconds call = std::chrono::seconds(60);
    qint64 bytes = 8 * 1024 * 1024; // of one answer
    int calls = 16;                 // that go on at the same time; the others wait for their turn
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

    // Calls `found` in this thread, unless `receiver` is gone by then.
    using Lookup = std::function<void(const QString &host, const QObject *receiver,
                                      const std::function<void(const QHostInfo &)> &found)>;
    static void lookUp(const QString &host, const QObject *receiver,
                       const std::function<void(const QHostInfo &)> &found);

    // With `isGuarded` it asks no address that is off limits (HostGuard.h), and `lookup` finds
    // those of a name.
    explicit ForgeHttp(const ForgeLimits &limits = {}, bool isGuarded = false,
                       Lookup lookup = lookUp);

    Answer get(QNetworkRequest request);
    Answer post(QNetworkRequest request, const QByteArray &body);

    // Whether the time of the whole call is over, or the thread is to stop.
    bool isOver() const;

private:
    // Why the host of `url` may not be asked; empty when it may.
    QString refusalOf(const QUrl &url) const;
    // How long the next wait may be.
    std::chrono::milliseconds limit() const;
    Answer send(QNetworkRequest &request, const QByteArray &method, const QByteArray &body);

    const ForgeLimits m_limits;
    const bool m_isGuarded;
    const Lookup m_lookup;
    const std::chrono::steady_clock::time_point m_end;
    QNetworkAccessManager m_network;
};

// A header as a whole number, which is not negative.
std::optional<qint64> numberIn(const QHttpHeaders &headers, QAnyStringView name);

} // namespace highraven
