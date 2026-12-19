#include "paired/OwnPairer.h"

#include "platform/core/PrivateFiles.h"
#include "secure/LocalPairing.h"

#include <QFileInfo>
#include <QLoggingCategory>

namespace highraven
{

using namespace Qt::StringLiterals;

OwnPairer::OwnPairer(const AppPaths &paths, QObject *parent)
    : QObject(parent), m_paths(paths), m_list(paths), m_lock(paths.collectorsFile() + u".pairing"_s)
{
}

OwnPairer::~OwnPairer() = default;

void OwnPairer::look()
{
    if (m_pairer)
        return;
    const QString folder = m_paths.dataFolder(App::Collector);
    const QFileInfo file(LocalPairing::fileIn(folder));
    if (!file.exists() || file.lastModified() == m_settled)
        return;
    QString error;
    const auto local = LocalPairing::read(folder, &error);
    // Not settled when it cannot be read: the collector writes a new one at its next start.
    if (!local)
        return;
    const auto isSettled = [&] {
        const auto content = m_list.load(&error);
        return content && (content->find(local->fingerprint) ||
                           content->declined.contains(local->fingerprint));
    };
    if (isSettled()) {
        m_settled = file.lastModified();
        return;
    }
    // The folder is Reporter's, which may never have run.
    if (!ensurePrivateFolder(m_paths.dataFolder(App::Reporter), &error) || !m_lock.tryLock(0))
        return;
    if (isSettled()) { // meanwhile
        m_lock.unlock();
        return;
    }
    m_pairer = std::make_unique<MachinePairer>(machineName(m_paths));
    connect(m_pairer.get(), &MachinePairer::paired, this, [this](const PairedCollector &collector) {
        KnownCollector known;
        known.id = collector.fingerprint;
        known.name = collector.name;
        known.isLocal = true;
        known.reporterToken = collector.tokens.reporter;
        known.uiToken = collector.tokens.ui;
        known.last = HostPort{collector.host, collector.port};
        QString error;
        if (!m_list.change([&known](PairedList::Content &content) { content.add(known); }, &error))
            qWarning("cannot store the collector of this computer: %s", qPrintable(error));
        end();
        emit paired();
    });
    // It may be off. The next look tries again.
    connect(m_pairer.get(), &MachinePairer::failed, this, &OwnPairer::end);
    m_pairer->startLocally(folder);
}

void OwnPairer::end()
{
    if (m_pairer)
        m_pairer.release()->deleteLater(); // it is the one that is speaking
    m_lock.unlock();
}

} // namespace highraven
