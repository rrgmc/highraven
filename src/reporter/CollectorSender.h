#pragma once

#include "reporter/ReporterConfig.h"
#include "reporter/SendQueue.h"

#include <QDateTime>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QTimer>

#include <chrono>

class QNetworkReply;

namespace highraven
{

// Sends one collector its events, oldest first, from a queue of its own on disk. A newer event
// never overtakes the queue. Each Reporter has one of these for every collector, and none waits for
// another.
//
// An event leaves the queue when the collector has answered for it: taken, or refused, which is
// logged. Whatever else goes wrong is tried again: first the collector is asked who it is
// (/healthz, without the token), every 5 s and then less often, up to every 30 s.
class CollectorSender : public QObject
{
    Q_OBJECT

public:
    struct Options {
        std::chrono::milliseconds firstPause{5000};
        std::chrono::milliseconds longestPause{30000};
        // Who it is takes no time to say. Over plain HTTP, Qt on macOS does not tell of a refused
        // connection (docs/platforms.md, "Qt"), so there only this limit notices it.
        std::chrono::milliseconds askLimit{5000};
        std::chrono::milliseconds answerLimit{30000}; // for events
        qsizetype batchEvents = 500;
        qint64 batchBytes = 4 * 1024 * 1024; // a collector takes 16 MB
        SendQueue::Limits limits;
    };

    // `folder` is the queue's.
    CollectorSender(const ReporterConfig::Collector &collector, const QString &folder,
                    const Options &options, QObject *parent = nullptr);
    ~CollectorSender() override;

    // Opens the queue, and begins to send what waits in it.
    bool start(QString *error);
    // True once the event is in the queue.
    bool send(const QJsonObject &event);
    // Sends nothing more. What is in the queue stays there.
    void stop();

    QString name() const { return m_collector.name; }
    const SendQueue &queue() const { return m_queue; }
    bool isReached() const { return m_reached; }
    // When it last took events, and the last thing that went wrong; empty while all is well.
    QDateTime lastSent() const { return m_lastSent; }
    QString lastError() const { return m_lastError; }
    qint64 refused() const { return m_refused; }

private:
    void ask();
    void asked(QNetworkReply *reply);
    void sendNext();
    void sent(QNetworkReply *reply, const SendQueue::Batch &batch);
    void logRefused(const QJsonObject &answer, const SendQueue::Batch &batch);
    void tryLater(const QString &error);
    QNetworkRequest request(const QString &path, std::chrono::milliseconds limit) const;
    void keepTidy();

    ReporterConfig::Collector m_collector;
    Options m_options;
    SendQueue m_queue;
    QNetworkAccessManager m_network;
    QPointer<QNetworkReply> m_reply; // of the one request at a time
    QTimer m_retry;
    QTimer m_tidy;
    std::chrono::milliseconds m_pause{0};
    qsizetype m_batchEvents = 0; // fewer while a batch is refused as a whole
    bool m_started = false;
    bool m_reached = false;
    QDateTime m_lastSent;
    QString m_lastError;
    qint64 m_refused = 0;
};

} // namespace highraven
