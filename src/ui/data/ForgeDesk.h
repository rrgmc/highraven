#pragma once

#include "forge/ForgeCalls.h"
#include "forge/ForgeConfig.h"
#include "ui/data/CollectorClient.h"

#include <QObject>
#include <QPointer>

#include <chrono>
#include <functional>
#include <vector>

namespace highraven
{

// Asks GitHub and GitLab from this computer, with the tokens that the collector gives its paired
// computers (docs/protocol.md, "The tokens for a paired computer"), for what the user looks at now
// and the collector would poll too seldom.
//
// The tokens are only ever in memory: they are in no file and no log, and are forgotten once the
// collector refuses this computer, or another one is shown.
class ForgeDesk : public QObject
{
    Q_OBJECT

public:
    struct Answer {
        // RateLimited and Rejected also stand for a token that is left alone for a while.
        ForgeAnswer::Outcome outcome = ForgeAnswer::Outcome::Failed;
        ForgeResult result; // only when it was answered
        QString error;
    };
    using Done = std::function<void(const Answer &answer)>;

    explicit ForgeDesk(CollectorClient &client, const ForgeLimits &limits = {},
                       QObject *parent = nullptr);
    ~ForgeDesk() override;

    // Whether there is a token for a repository such as "github.com/example/shop".
    bool canAsk(const QString &repo) const { return m_config.choose(repo).has_value(); }
    // Asks about that repository; the item's path is filled in here. `done` is called once, later,
    // unless `context` goes first. Questions for one token wait for each other, and go together.
    void ask(const QString &repo, ForgeItem item, QObject *context, const Done &done);

signals:
    // canAsk() can be different.
    void changed();

private:
    struct Question {
        ForgeItem item;
        QPointer<QObject> context;
        Done done;
    };
    // One token, with what is asked with it.
    struct Lane {
        int key = 0; // names it among the calls, whatever becomes of the others
        ForgeEntry entry;
        QList<Question> waiting;
        QList<Question> asked;
        std::chrono::steady_clock::time_point pausedUntil{};
        ForgeAnswer::Outcome whyPaused = ForgeAnswer::Outcome::RateLimited;
    };

    void load();
    void take(const ForgeConfig &config);
    void askNext(Lane &lane);
    void answered(int key, const ForgeAnswer &answer);
    void answerLater(const QList<Question> &questions, const Answer &answer);

    CollectorClient &m_client;
    QPointer<PinnedReply> m_reply;
    ForgeConfig m_config;
    std::vector<Lane> m_lanes; // by entry
    int m_lastKey = 0;
    ForgeCalls m_calls;
};

} // namespace highraven
