#pragma once

#include "protocol/EventStreamParser.h"
#include "protocol/Notice.h"

#include <QList>
#include <QObject>
#include <QPointer>
#include <QTimer>

#include <chrono>
#include <optional>

namespace highraven
{

class CollectorLink;
class PinnedReply;
struct PinnedAnswer;

// Listens to one paired collector's live stream for its notices (docs/protocol.md, "The live
// stream"), and again whenever it breaks, as long as the collector answers. Whether it does, and
// where, is the link's work, and so are its key and the token.
class NoticeStream : public QObject
{
    Q_OBJECT

public:
    struct Timing {
        std::chrono::milliseconds firstPause{2000};
        std::chrono::milliseconds longestPause{30000};
        // A collector begins its answer at once.
        std::chrono::milliseconds firstAnswer{5000};
        // Then it writes a comment every 25 s at least, so after this it is gone.
        std::chrono::milliseconds silence{60000};
    };

    // The link must outlive this.
    NoticeStream(CollectorLink &link, const Timing &timing, QObject *parent = nullptr);
    ~NoticeStream() override;

    // Goes on after the notice `lastId`; without one, from now on.
    void start(std::optional<qint64> lastId);
    void stop();

    bool isReached() const { return m_reached; }
    // The last notice that was seen, or the newest one there was at the beginning.
    std::optional<qint64> lastId() const { return m_lastId; }

signals:
    void reached();
    // An attempt ended, or the stream did. It tries again by itself.
    void failed(const QString &why);
    void received(const highraven::Notice &notice);
    // The user has dealt with these notices, here or on another device, now or earlier.
    void handled(const QList<qint64> &ids);

private:
    void linkChanged();
    void listen();
    void read(const QByteArray &data);
    void take(const EventStreamParser::Message &message);
    void ended(const PinnedAnswer &answer);
    void breakOff(const QString &why);
    void drop();

    CollectorLink &m_link;
    const Timing m_timing;
    QPointer<PinnedReply> m_reply;
    int m_status = 0; // of the reply, once it has one
    EventStreamParser m_parser;
    QTimer m_firstAnswer;
    QTimer m_retry;
    std::chrono::milliseconds m_pause;
    std::optional<qint64> m_lastId;
    QString m_said; // the last problem, logged once
    bool m_started = false;
    bool m_wasAnswering = false; // the link
    bool m_reached = false;
};

} // namespace highraven
