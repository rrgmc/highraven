#pragma once

#include "collector/CollectorConfig.h"
#include "paired/CollectorLink.h"
#include "paired/CollectorSearch.h"
#include "paired/PairedList.h"

#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QTimer>

#include <chrono>
#include <functional>
#include <memory>

namespace highraven
{

// A primary that took another's place with Make This the Primary tells the old one when it is back
// (docs/protocol.md, "Stepping down"), so that there stays one root: for 30 days after it took the
// place, it looks for the old primary once a minute, where it answered last, where the user said
// it is, and by its key in discovery, and sends it POST /machines/this/primary with `since`. It
// uses the token that this computer had for its collector as a secondary of the old one, from the
// list of collectors. The old primary's owner then answers there whether it becomes a secondary of
// this one, or is turned off.
class ReplacedPrimary : public QObject
{
    Q_OBJECT

public:
    using Clock = std::function<Time()>;
    struct Timing {
        CollectorLink::Timing link = {.lookEvery = std::chrono::minutes(1),
                                      .firstPause = std::chrono::minutes(1),
                                      .lastPause = std::chrono::minutes(1)};
        // While the old primary's owner has not answered, and the list of collectors has no token.
        std::chrono::milliseconds askEvery = std::chrono::minutes(1);
        std::chrono::milliseconds answerLimit = std::chrono::seconds(30);
        // After `since`, it looks no more.
        std::chrono::milliseconds lookFor = std::chrono::days(30);
    };

    enum class State {
        Looking, // for the old primary, which has not answered yet
        NoToken, // the list of collectors has no token of the old primary for this collector
        Asked,   // the old primary asks its owner
        Told,    // it stepped down for this one: done
        Other,   // it names another one in its place: done
        Refused, // it does not take the token, is too old, or is a secondary itself: done
        Over,    // the 30 days are over
    };

    // `replaces` is the old primary, `own` this collector's key.
    ReplacedPrimary(const AppPaths &paths, const CollectorConfig::Replacement &replaces,
                    const Fingerprint &own, Clock clock, Timing timing, QObject *parent = nullptr);
    ~ReplacedPrimary() override;

    void start();
    State state() const { return m_state; }
    // For the collector's status: the old primary, and how telling it goes.
    QJsonObject status() const;

signals:
    void stateChanged();

private:
    void readList();
    void tell();
    void heard(const PinnedAnswer &answer);
    void end(State state, const QString &why = {});
    void setState(State state, const QString &why = {});
    bool isOver() const;

    const AppPaths m_paths;
    const CollectorConfig::Replacement m_replaces;
    const Fingerprint m_own;
    const Clock m_clock;
    const Timing m_timing;
    PairedList m_list;
    CollectorSearch m_search;
    std::unique_ptr<CollectorLink> m_link;
    QPointer<PinnedReply> m_reply;
    QTimer m_next;
    State m_state = State::Looking;
    QString m_why;
    QString m_other; // of Other: the one that the old primary names
};

} // namespace highraven
