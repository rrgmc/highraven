#pragma once

#include "collector/ForgePlan.h"
#include "collector/ForgeStore.h"
#include "collector/ForgeView.h"
#include "forge/ForgeCalls.h"
#include "platform/core/Pace.h"
#include "protocol/ForgeToken.h"
#include "protocol/NoticeRules.h"

#include <QObject>
#include <QSet>
#include <QTimer>

#include <chrono>
#include <functional>
#include <map>
#include <vector>

namespace highraven
{

class Board;

// Asks GitHub and GitLab about the pull requests and checks of the sessions' repositories, keeps
// the answers, and tells the board (docs/collector.md, "Pull requests and CI"). It asks on threads
// of their own and only works on the answers in this one, so it never holds it up.
class ForgePoller : public QObject, public ForgeView
{
    Q_OBJECT

public:
    struct Settings {
        ForgeConfig config;
        NoticeRules notices;
        std::chrono::milliseconds keep{}; // what was not asked about for so long is deleted; 0 for
                                          // never
        std::function<Time()> clock;      // the board's
        ForgeLimits limits = {};
        // How often it ticks by itself, and when it first does after start().
        std::chrono::milliseconds tick = paced(std::chrono::seconds(15));
        std::chrono::milliseconds firstTick = std::chrono::seconds(1);
    };

    // Reads what is stored, and shows it in the board's sessions until it is destroyed. Throws a
    // StoreError.
    ForgePoller(Board &board, Store &store, Settings settings, QObject *parent = nullptr);
    ~ForgePoller() override;

    // Ticks by itself from now on.
    void start();
    // Asks for what is due, with one call for each token that has none under way.
    void tick();
    // Drops the calls under way. Takes half a second at most.
    void stop();
    bool isAsking() const { return !m_asked.empty(); }

    // While quiet it asks the forges nothing, and only shows what it knows (docs/one-app.md, "When
    // it works, and when it is quiet"): a secondary that nobody follows. When that ends, it asks at
    // once. Calls under way go on.
    void setQuiet(bool quiet);
    bool isQuiet() const { return m_quiet; }

    // Goes on with these tokens, and asks with a new one at once. One that stays the same goes on
    // as it was, but for the one with the ID `tryNow`.
    void setConfig(const ForgeConfig &config, const QString &tryNow = {});
    // Remembers which entries another computer added, by their digests: it asks nothing off limits
    // for those (ForgeEntry::isByOther). Counts from the next setConfig() on, so that they are
    // known before config.json has them. Throws a StoreError.
    void setByOthers(const QSet<QString> &digests);
    const QSet<QString> &byOthers() const { return m_byOthers; }
    void setRules(const NoticeRules &notices, std::chrono::milliseconds keep)
    {
        m_settings.notices = notices;
        m_settings.keep = keep;
    }
    // In the order of the config.
    QList<ForgeToken> tokens() const;

    QList<RepoStatus> statusOf(const Session &session) const override;
    QList<ForgeTrouble> troubles() const override;

private:
    struct Token {
        int key = 0; // names it among the calls, whatever becomes of the others
        bool hasAnswered = false;
        bool isRejected = false;
        Time pausedUntil{};
        Time lowUntil{}; // little of its quota is left until then
        int batch = 1;   // how many items it may ask at once
        QString lastError;
    };
    struct Asked {
        Time at{};
        QList<ForgeWork> work;
    };

    Token newToken(const ForgeEntry &entry);
    QSet<QString> concernedSessions() const;
    void forgetRefusals();
    void warnOfPlainHttp() const;
    QList<ForgeSession> sessions() const;
    void poll();
    void take(int key, const ForgeAnswer &answer);
    void noteToken(int entry, const ForgeAnswer &answer, qsizetype asked);
    void noteResult(const ForgeWork &work, const ForgeResult &result, Time at,
                    ForgeTables &changed) const;
    void noteTag(const ForgeWork &work, const ForgeResult &result, Time at,
                 ForgeTables &changed) const;
    void notePull(const QString &repo, const ForgePull &pull, Time at, ForgeTables &changed) const;
    std::optional<Checks> summary(const QString &repo, const QList<ForgeCheck> &checks, Time at,
                                  ForgeTables &changed) const;
    void keep(const ForgeTables &changed);
    void tellSessions(const std::function<bool(const ForgeSession &)> &isConcerned);
    void tellTroubles();
    void endWaits(const QList<ForgeSession> &sessions);
    void prune();

    Board &m_board;
    Store &m_store;
    ForgeStore m_forgeStore;
    Settings m_settings;
    ForgeTables m_tables;
    QSet<QString> m_byOthers;
    std::vector<Token> m_tokens; // by entry
    int m_lastKey = 0;
    std::map<int, Asked> m_asked; // the calls under way, by Token::key
    QHash<QString, Time> m_tried; // when a question was last asked in vain
    QSet<QString> m_warned;       // so that each shows in the log once
    QList<ForgeTrouble> m_told;   // the troubles that the board knows of
    Time m_prunedAt{};
    bool m_quiet = false;
    QTimer m_tick;
    ForgeCalls m_calls;
};

} // namespace highraven
