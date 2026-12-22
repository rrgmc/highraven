#pragma once

#include "platform/core/Pace.h"
#include "secure/PinnedClient.h"
#include "watcher/SendQueue.h"

#include <QDateTime>
#include <QObject>
#include <QPointer>
#include <QTimer>

#include <chrono>

namespace highraven
{

class CollectorLink;

// Sends one collector its events, oldest first, from a queue of its own on disk. A newer event
// never overtakes the queue. Watcher has one of these for every paired collector, and none waits
// for another.
//
// An event leaves the queue when the collector has answered for it: taken, or refused, which is
// logged. Whatever else goes wrong is tried again. Whether the collector is there, and where, is
// the link's work.
class CollectorSender : public QObject
{
    Q_OBJECT

public:
    struct Options {
        // After an answer that is none, such as "busy": from the first to the longest, doubling.
        std::chrono::milliseconds firstPause = paced(std::chrono::milliseconds(5000));
        std::chrono::milliseconds longestPause = paced(std::chrono::milliseconds(30000));
        std::chrono::milliseconds answerLimit{30000};
        qsizetype batchEvents = 500;
        qint64 batchBytes = 4 * 1024 * 1024; // a collector takes 16 MB
        SendQueue::Limits limits;
    };

    // `folder` is the queue's. The link must outlive this.
    CollectorSender(CollectorLink &link, const QString &folder, const Options &options,
                    QObject *parent = nullptr);
    ~CollectorSender() override;

    // Opens the queue, and begins to send what waits in it.
    bool start(QString *error);
    // True once the event is in the queue.
    bool send(const QJsonObject &event);
    // Sends nothing more. What is in the queue stays there.
    void stop();
    // Takes the events of another queue after its own, and deletes that one: what waited for a
    // collector that this computer moved away from goes to the one that took its place
    // (docs/protocol.md, "A computer moving"). The collector ignores those that it has already. On
    // failure that queue stays, with what was not taken yet.
    bool adopt(const QString &folder, QString *error);

    const CollectorLink &link() const { return m_link; }
    const SendQueue &queue() const { return m_queue; }
    // When it last took events, and the last thing that went wrong; empty while all is well.
    QDateTime lastSent() const { return m_lastSent; }
    QString lastError() const;
    qint64 refused() const { return m_refused; }

private:
    void linkChanged();
    void sendNext();
    void sent(const PinnedAnswer &answer, const SendQueue::Batch &batch);
    void logRefused(const QJsonObject &answer, const SendQueue::Batch &batch);
    void tryLater(const QString &error);
    void keepTidy();

    CollectorLink &m_link;
    Options m_options;
    SendQueue m_queue;
    QPointer<PinnedReply> m_reply; // of the one request at a time
    QTimer m_retry;                // runs while it waits
    QTimer m_tidy;
    std::chrono::milliseconds m_pause{0};
    qsizetype m_batchEvents = 0; // fewer while a batch is refused as a whole
    bool m_started = false;
    bool m_wasAnswering = false;
    QDateTime m_lastSent;
    QString m_lastError;
    qint64 m_refused = 0;
};

} // namespace highraven
