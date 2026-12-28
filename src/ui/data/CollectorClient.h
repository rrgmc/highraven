#pragma once

#include "protocol/Account.h"
#include "protocol/Category.h"
#include "protocol/EventStreamParser.h"
#include "protocol/ForgeTrouble.h"
#include "protocol/MachineLoad.h"
#include "protocol/Notice.h"
#include "protocol/PillLook.h"
#include "protocol/Session.h"
#include "protocol/Usage.h"
#include "secure/PinnedClient.h"

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QTimer>
#include <QUrlQuery>

#include <chrono>
#include <functional>

namespace highraven
{

class CollectorChoice;

// The one connection of the UI to the collector it shows: the live stream, which it opens again
// whenever it ends, and the requests (docs/protocol.md, "API"). What is known is kept by
// CollectorData. It tells the collector that it follows it, with each stream, and tells it when it
// no longer does: a secondary asks GitHub and GitLab only while it is followed.
class CollectorClient : public QObject
{
    Q_OBJECT

public:
    struct Timing {
        // Between two attempts, growing from the first to the last.
        std::chrono::milliseconds firstRetry = std::chrono::milliseconds(500);
        std::chrono::milliseconds lastRetry = std::chrono::seconds(15);
        // A collector begins its answer at once, and a computer that is off says nothing at all.
        std::chrono::milliseconds firstAnswer = std::chrono::seconds(5);
        // Then it says something every 25 s, so a longer silence is a lost connection.
        std::chrono::milliseconds silence = std::chrono::seconds(60);
        std::chrono::milliseconds request = std::chrono::seconds(20);
    };

    enum class State {
        NoCollector, // nothing to connect to
        Connecting,  // for the first time, or to another one
        Connected,
        Paused,  // by the user: nothing is sent until they go on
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

    virtual void start();
    virtual void reconnect(); // now, instead of at the next attempt; not while paused
    // Closes the stream and opens none until it is taken back.
    virtual void setPaused(bool paused);
    bool isPaused() const { return m_paused; }

    State state() const { return m_state; }
    // Why it is not connected, in words.
    QString problem() const { return m_problem; }

    // Sends a request. `done` is called once, later, unless `context` goes first, or the returned
    // request is dropped with cancel(). The path may hold any character: it is encoded here.
    virtual PinnedReply *get(const QString &path, const QUrlQuery &query, QObject *context,
                             const Done &done);
    virtual PinnedReply *send(const QByteArray &method, const QString &path,
                              const QJsonObject &body, QObject *context, const Done &done);
    static void cancel(PinnedReply *reply);

signals:
    void stateChanged();
    // Load everything: also right after connecting. `newestNotice` is the last notice before it:
    // what is loaded now is at least as new.
    void reset(qint64 newestNotice);
    void sessionChanged(const highraven::Session &session);
    void categoriesChanged(const highraven::Categories &categories);
    void looksChanged(const highraven::PillLooks &looks);
    void accountsChanged(const QList<highraven::Account> &accounts);
    void activityChanged();
    void forgeTroublesChanged(const QList<highraven::ForgeTrouble> &troubles);
    void usageChanged(const QList<UsageReading> &usage);
    void machineLoadsChanged(const QList<MachineLoad> &loads);
    void settingsChanged(); // ask for them again
    // For what the windows show. The notifications come from Notices, which has a stream of its own
    // to every collector.
    void noticeSent(const highraven::Notice &notice);
    void noticesHandled(const QList<qint64> &notices);

protected:
    // For subclasses (such as in-memory test clients) that supply their own transport instead of
    // opening an HTTPS stream through CollectorChoice.
    struct CustomTransport {
    };
    CollectorClient(CustomTransport, CollectorChoice &choice, QObject *parent = nullptr);

    CollectorChoice &choice() const { return m_choice; }
    void setState(State state, const QString &problem = {});
    void setPausedState(bool paused) { m_paused = paused; }

private:
    PinnedReply *ask(const QByteArray &method, const QByteArray &path, const QJsonObject &body,
                     QObject *context, const Done &done);
    void connectStream();
    void closeStream();
    void read(const QByteArray &data);
    void streamEnded(const PinnedAnswer &answer);
    void take(const EventStreamParser::Message &message);
    void retryLater();
    // Says so to that collector, after what it is being told already.
    void tellFollowing(const QString &id, bool following);
    void tellNext(const QString &id);
    // To the one that it followed, unless that is `except`.
    void stopFollowing(const QString &except = {});

    CollectorChoice &m_choice;
    const Timing m_timing;
    QPointer<PinnedReply> m_stream;
    int m_status = 0;     // of the stream; 0 before its answer
    QByteArray m_refusal; // the body of one that is no stream
    EventStreamParser m_parser;
    QTimer m_retry;
    QTimer m_firstAnswer;
    std::chrono::milliseconds m_wait;
    State m_state = State::NoCollector;
    QString m_problem;
    QString m_followed;            // the ID of the collector that was told so
    QHash<QString, bool> m_toTell; // whether it is followed, by the ID, once it can be told
    QSet<QString> m_telling;       // the IDs of those that have not answered yet
    QTimer m_tellAgain;            // that it is followed, after a failure
    bool m_started = false;
    bool m_paused = false;
};

} // namespace highraven
