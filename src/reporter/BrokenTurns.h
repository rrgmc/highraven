#pragma once

#include "reporter/Aside.h"
#include "reporter/Transcript.h"

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QString>
#include <QTimer>

#include <chrono>
#include <optional>

namespace highraven
{

class SessionCache;
class SessionQueues;
struct CachedSession;

// Ends the turns that I broke off, or whose approval I declined, where the agent's hooks say
// nothing of that and its transcript does (docs/reporter.md, "Turns that end without a word"). It
// looks only once an open turn is silent, at the last line alone, and ever less often.
class BrokenTurns : public QObject
{
    Q_OBJECT

public:
    struct Options {
        // After that much silence, and then after a tenth of the silence so far, between these.
        std::chrono::milliseconds least{3000};
        std::chrono::milliseconds most{300000};
        // A line that is newer may have one behind it in a moment.
        std::chrono::milliseconds settle{2000};
        std::chrono::milliseconds limit{2000}; // of one look
    };

    // `cache` and `queues` must outlive it.
    BrokenTurns(SessionCache &cache, SessionQueues &queues, const Options &options,
                QObject *parent = nullptr);
    ~BrokenTurns() override;

    // With the turns that were open before a restart.
    void start();

    // Whether the turn is over with this as the last step of its transcript.
    static bool isBrokenOff(const CachedSession &session, const TranscriptStep &last);

private:
    struct Silence {
        QString event; // the last one before it
        qint64 since = 0;
        qint64 next = 0;
        bool looking = false;
        std::optional<TranscriptEnd> end; // as it was seen last
    };

    void follow(const QString &key);
    void lookAtAll();
    void look(const QString &key);
    void looked(const QString &key, const QString &event, const std::optional<TranscriptEnd> &end);
    void setTimer();

    SessionCache &m_cache;
    SessionQueues &m_queues;
    Options m_options;
    QHash<QString, Silence> m_silences;
    QElapsedTimer m_clock;
    QTimer m_timer;
    Aside m_aside; // ends first, so nothing comes back to a half-gone object
};

} // namespace highraven
