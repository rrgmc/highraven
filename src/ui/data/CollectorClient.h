#pragma once

#include "protocol/Category.h"
#include "protocol/EventStreamParser.h"
#include "protocol/Session.h"

#include <QElapsedTimer>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QUrlQuery>

#include <chrono>
#include <functional>

namespace highraven
{

class CollectorChoice;

// The one connection of the UI to the collector it shows: the live stream, which it opens again
// whenever it ends, and the requests (docs/protocol.md, "API"). What is known is kept by
// CollectorData.
class CollectorClient : public QObject
{
    Q_OBJECT

public:
    struct Timing {
        // Between two attempts, growing from the first to the last.
        std::chrono::milliseconds firstRetry = std::chrono::milliseconds(500);
        std::chrono::milliseconds lastRetry = std::chrono::seconds(15);
        // A collector begins its answer at once. Over plain HTTP, Qt on macOS does not say when a
        // connection is refused (docs/platforms.md, "Qt"), so only this limit notices that.
        std::chrono::milliseconds firstAnswer = std::chrono::seconds(5);
        // Then it says something every 25 s, so a longer silence is a lost connection.
        std::chrono::milliseconds silence = std::chrono::seconds(60);
        std::chrono::milliseconds request = std::chrono::seconds(20);
    };

    enum class State {
        NoCollector, // nothing to connect to
        Connecting,  // for the first time, or to another one
        Connected,
        Offline, // it does not answer
        Refused  // it answers, and does not let us in
    };

    struct Answer {
        int status = 0; // 0 when there was no answer
        QJsonObject json;
        QString error; // in words; empty when it worked

        bool ok() const { return error.isEmpty(); }
        bool isNotFound() const { return status == 404; }
    };
    using Done = std::function<void(const Answer &answer)>;

    CollectorClient(CollectorChoice &choice, const Timing &timing, QObject *parent = nullptr);
    ~CollectorClient() override;

    void start();
    void reconnect(); // now, instead of at the next attempt

    State state() const { return m_state; }
    // Why it is not connected, in words.
    QString problem() const { return m_problem; }

    // Sends a request. `done` is called once, later, unless `context` goes first, or the returned
    // request is dropped with cancel(). The path may hold any character: it is encoded here.
    QNetworkReply *get(const QString &path, const QUrlQuery &query, QObject *context,
                       const Done &done);
    QNetworkReply *send(const QByteArray &method, const QString &path, const QJsonObject &body,
                        QObject *context, const Done &done);
    static void cancel(QNetworkReply *reply);

signals:
    void stateChanged();
    void reset(); // load everything: also right after connecting
    void sessionChanged(const highraven::Session &session);
    void categoriesChanged(const highraven::Categories &categories);
    void activityChanged();

private:
    QNetworkRequest request(const QString &path, const QUrlQuery &query = {}) const;
    QNetworkReply *track(QNetworkReply *reply, QObject *context, const Done &done);
    void connectStream();
    void closeStream();
    void read();
    void streamEnded();
    void take(const EventStreamParser::Message &message);
    void retryLater();
    void setState(State state, const QString &problem = {});

    CollectorChoice &m_choice;
    const Timing m_timing;
    QNetworkAccessManager m_network;
    QPointer<QNetworkReply> m_stream;
    EventStreamParser m_parser;
    QTimer m_retry;
    QTimer m_silence;
    std::chrono::milliseconds m_wait;
    State m_state = State::NoCollector;
    QString m_problem;
    bool m_started = false;
};

} // namespace highraven
