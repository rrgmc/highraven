#pragma once

#include "paired/PairedList.h"
#include "platform/core/Pace.h"
#include "secure/PinnedClient.h"

#include <QObject>
#include <QTimer>

#include <chrono>
#include <memory>

namespace highraven
{

// What a paired collector is to this computer's collector, as GET /settings with the UI's token
// says: one to copy from, or not (docs/one-app.md, "Primary and secondary").
enum class CopiedFrom {
    Primary,
    Secondary, // a secondary is never copied from
    TooOld,    // it knows no /settings
    Refused,   // it does not take this computer's token, or refuses to say
    Silent,    // it does not answer now
};

// Asks a paired collector what it is, once. Each answer in words for people.
class CopiedFromAsk : public QObject
{
    Q_OBJECT

public:
    CopiedFromAsk(const KnownCollector &collector,
                  std::chrono::milliseconds limit = std::chrono::seconds(10),
                  QObject *parent = nullptr);
    ~CopiedFromAsk() override;

signals:
    // Once. `why` is empty for a primary.
    void answered(highraven::CopiedFrom what, const QString &why);

private:
    PinnedClient m_client;
};

// Asks a paired collector to let this computer's collector be its secondary (docs/protocol.md, "A
// secondary's token"), after the pairing: whether it is a primary, then POST /machines/this/
// secondary with the UI's token, again and again until its owner says yes. The token goes into the
// list of collectors, where this computer's collector finds it.
class SecondaryRequest : public QObject
{
    Q_OBJECT

public:
    struct Options {
        // While its owner has not answered, or it does not answer.
        std::chrono::milliseconds askEvery = paced(std::chrono::seconds(3));
        std::chrono::milliseconds answerLimit = std::chrono::seconds(10);
    };

    SecondaryRequest(const AppPaths &paths, const KnownCollector &primary, Options options,
                     QObject *parent = nullptr);
    ~SecondaryRequest() override;

    void start();
    const KnownCollector &primary() const { return m_primary; }

signals:
    // It has asked, and waits for the yes. `why` says what keeps it from asking now, such as a
    // primary that does not answer, and is empty when it waits only for the yes.
    void waiting(const QString &why);
    // The token is in the list, as `primary` has it now. Ends it.
    void allowed(const highraven::KnownCollector &primary);
    // In words for people. Ends it.
    void failed(const QString &why);

private:
    void check();
    void ask();
    void again(const QString &why);
    void take(const QByteArray &token);

    const AppPaths m_paths;
    KnownCollector m_primary;
    const Options m_options;
    std::unique_ptr<PinnedClient> m_client;
    std::unique_ptr<CopiedFromAsk> m_check;
    QTimer m_next;
    bool m_isPrimary = false; // it said so
};

} // namespace highraven
