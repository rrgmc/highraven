#pragma once

#include "paired/PairedList.h"
#include "secure/MachinePairer.h"

#include <QDateTime>
#include <QLockFile>
#include <QObject>

#include <memory>

namespace highraven
{

// Pairs this computer with the collector that runs on it, which takes no user (secure/
// LocalPairing.h). Reporter and the UI both look for one, so whoever comes first takes a lock, and
// the other one finds the entry in the list they share: the collector gets one machine.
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
    void end();

    const AppPaths m_paths;
    const PairedList m_list;
    QLockFile m_lock;
    std::unique_ptr<MachinePairer> m_pairer;
    QDateTime m_settled; // the time of the pairing.json that needs nothing more
};

} // namespace highraven
