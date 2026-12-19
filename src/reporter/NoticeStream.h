#pragma once

#include "protocol/EventStreamParser.h"
#include "protocol/Notice.h"
#include "reporter/ReporterConfig.h"

#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QTimer>

#include <chrono>

class QNetworkReply;

namespace highraven
{

// Listens to one collector's live stream for its notices (docs/protocol.md, "The live stream"), and
// connects again whenever it breaks. First the collector is asked who it is, without the token.
class NoticeStream : public QObject
{
    Q_OBJECT

public:
    struct Timing {
        std::chrono::milliseconds firstPause{2000};
        std::chrono::milliseconds longestPause{30000};
        // A collector begins its answer at once. Over plain HTTP, Qt on macOS does not say when a
        // connection is refused (docs/platforms.md, "Qt"), so only this limit notices that.
        std::chrono::milliseconds firstAnswer{5000};
        // Then it writes a comment every 25 s at least, so after this it is gone.
        std::chrono::milliseconds silence{60000};
    };

    NoticeStream(const ReporterConfig::Collector &collector, const Timing &timing,
                 QObject *parent = nullptr);
    ~NoticeStream() override;

    // Goes on after the notice `lastId`; without one, from now on.
    void start(std::optional<qint64> lastId);
    void stop();

    QString name() const { return m_collector.name; }
    bool isReached() const { return m_reached; }
    // The last notice that was seen, or the newest one there was at the beginning.
    std::optional<qint64> lastId() const { return m_lastId; }

signals:
    void reached();
    void lost();
    // An attempt ended, or the stream did. It tries again by itself.
    void failed(const QString &why);
    void received(const highraven::Notice &notice);

private:
    void ask();
    void listen();
    void read();
    void take(const EventStreamParser::Message &message);
    void breakOff(const QString &why);
    void drop();
    QNetworkRequest request(const QString &path) const;

    const ReporterConfig::Collector m_collector;
    const Timing m_timing;
    QNetworkAccessManager m_network;
    QPointer<QNetworkReply> m_reply;
    EventStreamParser m_parser;
    QTimer m_silence;
    QTimer m_retry;
    std::chrono::milliseconds m_pause;
    std::optional<qint64> m_lastId;
    QString m_said; // the last problem, logged once
    bool m_reached = false;
};

} // namespace highraven
