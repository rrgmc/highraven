#pragma once

#include "paired/PairedList.h"
#include "secure/MachinePairer.h"
#include "secure/PinnedClient.h"

#include <QDateTime>
#include <QLockFile>
#include <QObject>

#include <memory>
#include <utility>

namespace highraven
{

struct LocalPairing;

// Pairs this computer with the collector that runs on it, which takes no user (secure/
// LocalPairing.h). Watcher and the UI both look for one, so whoever comes first takes a lock, and
// the other one finds the entry in the list they share: the collector gets one machine.
//
// One that is on the list already may have been paired over the network, with "Connect to a
// Collector…". Its collector then has this computer as another one, which it refuses as a secondary
// that takes no other computers. So it is asked, and paired again when that is so.
class OwnPairer : public QObject
{
    Q_OBJECT

public:
    explicit OwnPairer(const AppPaths &paths, QObject *parent = nullptr);
    ~OwnPairer() override;

    // Cheap when there is nothing to do. To be called now and then.
    void look();

signals:
    void paired();

private:
    // Asks the collector whether it has this computer as its own.
    void check(const LocalPairing &local, const QByteArray &uiToken);
    void checked(const Fingerprint &id, const QByteArray &uiToken, const PinnedAnswer &answer);
    // In place of the entry with that token, or as a new one when it is empty.
    void pair(const Fingerprint &id, const QByteArray &replacedToken);
    void end();

    const AppPaths m_paths;
    const PairedList m_list;
    QLockFile m_lock;
    std::unique_ptr<MachinePairer> m_pairer;
    std::unique_ptr<PinnedClient> m_client; // while it is asked
    // The times of pairing.json, which each start of the collector writes, and of the list.
    std::pair<QDateTime, QDateTime> m_seen;
    bool m_isSettled = false; // those two need nothing more
    int m_silences = 0;       // questions without an answer since
};

} // namespace highraven
