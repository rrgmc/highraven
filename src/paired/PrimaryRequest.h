#pragma once

#include "paired/PairedList.h"
#include "platform/core/Pace.h"
#include "secure/PinnedClient.h"

#include <QObject>
#include <QTimer>

#include <chrono>
#include <memory>
#include <optional>

namespace highraven
{

// What an old primary answers to POST /machines/this/primary (docs/protocol.md, "Stepping down").
struct StepDownAnswer {
    enum class State {
        Asked,       // its owner has not answered yet
        Refused,     // its owner said no
        SteppedDown, // for `primary`
    };
    State state = State::Asked;
    std::optional<Successor> primary;
    // Of SteppedDown: the revision of its last list of machines, which the new primary fetches
    // before it becomes the primary. 0 when it does not say.
    qint64 revision = 0;

    // Nothing for anything else.
    static std::optional<StepDownAnswer> fromJson(const QJsonObject &json);
};

// Make This the Primary while the old primary still answers (docs/protocol.md, "Stepping down"):
// asks it with POST /machines/this/primary and this computer's token for its collector, and asks
// again every few seconds until its owner has answered there. It knows the old primary by its key,
// and asks where it answered last, or else where the user said it is.
class PrimaryRequest : public QObject
{
    Q_OBJECT

public:
    struct Options {
        std::chrono::milliseconds askEvery = paced(std::chrono::seconds(3));
        std::chrono::milliseconds answerLimit = std::chrono::seconds(10);
    };

    // `primary` is the old one, as this computer's list of collectors has it, and `own` the key of
    // this computer's collector, which asks.
    PrimaryRequest(const KnownCollector &primary, const Fingerprint &own, Options options,
                   QObject *parent = nullptr);
    ~PrimaryRequest() override;

    void start();
    const KnownCollector &primary() const { return m_primary; }

signals:
    // It asked, and waits for the answer of the old primary's owner.
    void waiting();
    // The old primary does not answer now, and it goes on asking. `hasAnswered` is whether it ever
    // did since start().
    void silent(bool hasAnswered);
    // Its owner said no. Ends it.
    void refused();
    // It stepped down for this computer's collector, whose last list of machines has that revision
    // (0 for not said). Ends it.
    void steppedDown(qint64 revision);
    // It stepped down for another one already, or another one took its place. Ends it.
    void steppedDownForAnother(const highraven::Successor &primary);
    // It cannot be asked, in words for people: too old, or it does not know the token. Ends it.
    void failed(const QString &why);

private:
    void ask();
    void take(const PinnedAnswer &answer);
    void again();

    const KnownCollector m_primary;
    const Fingerprint m_own;
    const Options m_options;
    std::unique_ptr<PinnedClient> m_client;
    QTimer m_next;
    bool m_hasAnswered = false;
};

} // namespace highraven
