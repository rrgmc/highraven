#include "paired/OwnPairer.h"

#include "platform/core/PrivateFiles.h"
#include "protocol/Machine.h"
#include "protocol/ProtocolVersion.h"
#include "secure/LocalPairing.h"

#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QLoggingCategory>

#include <algorithm>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

// The collector may be off, and writes its file again when it starts. So a few are enough.
constexpr int kLongestSilence = 5;

// Whether the collector has the computer that asked for its machines as another one.
bool isTakenForAnother(const PinnedAnswer &answer)
{
    const QJsonObject body = answer.json().value_or(QJsonObject());
    if (answer.status == 503)
        return body.value("error"_L1) == "others_off"_L1;
    if (answer.status != 200)
        return false;
    const QJsonArray machines = body.value("machines"_L1).toArray();
    return std::ranges::any_of(machines, [](const QJsonValue &value) {
        const Machine machine = Machine::fromJson(value.toObject());
        return machine.isAsking && !machine.isLocal;
    });
}

} // namespace

OwnPairer::OwnPairer(const AppPaths &paths, QObject *parent)
    : QObject(parent), m_paths(paths), m_list(paths), m_lock(paths.collectorsFile() + u".pairing"_s)
{
}

OwnPairer::~OwnPairer()
{
    if (m_client)
        m_client->stopTelling(this);
}

void OwnPairer::look()
{
    if (m_pairer || m_client)
        return;
    const QString folder = m_paths.dataFolder(App::Collector);
    const QFileInfo file(LocalPairing::fileIn(folder));
    if (!file.exists())
        return;
    const std::pair seen(file.lastModified(), QFileInfo(m_list.path()).lastModified());
    if (seen != m_seen) {
        m_seen = seen;
        m_isSettled = false;
        m_silences = 0;
    }
    if (m_isSettled)
        return;
    QString error;
    const auto local = LocalPairing::read(folder, &error);
    // Not settled when one cannot be read: the collector writes a new file at its next start.
    const auto content = m_list.load(&error);
    if (!local || !content)
        return;
    if (const KnownCollector *known = content->find(local->fingerprint))
        check(*local, known->uiToken);
    else if (content->declined.contains(local->fingerprint))
        m_isSettled = true;
    else
        pair(local->fingerprint, {});
}

void OwnPairer::check(const LocalPairing &local, const QByteArray &uiToken)
{
    m_client = std::make_unique<PinnedClient>(local.fingerprint);
    m_client->setAddress(u"127.0.0.1"_s, local.port);
    m_client->setHeader(kProtocolHeader, QByteArray::number(protocolVersion()));
    m_client->setToken(uiToken);
    connect(m_client->send("GET", "/machines", {}, 5s), &PinnedReply::finished, this,
            [this, id = local.fingerprint, uiToken](const PinnedAnswer &answer) {
                m_client.release()->deleteLater(); // it is the one that is speaking
                checked(id, uiToken, answer);
            });
}

void OwnPairer::checked(const Fingerprint &id, const QByteArray &uiToken,
                        const PinnedAnswer &answer)
{
    if (answer.result != PinnedAnswer::Result::Answered)
        m_isSettled = ++m_silences >= kLongestSilence;
    else if (isTakenForAnother(answer))
        pair(id, uiToken);
    else
        m_isSettled = true; // also when it removed this computer, which is its user's wish
}

void OwnPairer::pair(const Fingerprint &id, const QByteArray &replacedToken)
{
    // The folder is Watcher's, which may never have run.
    QString error;
    if (!ensurePrivateFolder(m_paths.dataFolder(App::Watcher), &error) || !m_lock.tryLock(0))
        return;
    // Another program may have done it meanwhile.
    const auto content = m_list.load(&error);
    const KnownCollector *known = content ? content->find(id) : nullptr;
    if (!content || content->declined.contains(id) ||
        (known ? known->uiToken : QByteArray()) != replacedToken) {
        m_lock.unlock();
        return;
    }
    if (known)
        qInfo("the collector of this computer has it as another one: pairing again");
    m_pairer = std::make_unique<MachinePairer>(machineName(m_paths));
    connect(m_pairer.get(), &MachinePairer::paired, this, [this](const PairedCollector &collector) {
        KnownCollector known;
        known.id = collector.fingerprint;
        known.name = collector.name;
        known.isLocal = true;
        known.watcherToken = collector.tokens.watcher;
        known.uiToken = collector.tokens.ui;
        known.last = HostPort{collector.host, collector.port};
        QString error;
        const bool done = m_list.change(
            [&known](PairedList::Content &content) {
                if (const KnownCollector *before = content.find(known.id))
                    known.successors = before->successors;
                content.add(known);
            },
            &error);
        if (!done)
            qWarning("cannot store the collector of this computer: %s", qPrintable(error));
        end();
        emit paired();
    });
    // It may be off. The next look tries again.
    connect(m_pairer.get(), &MachinePairer::failed, this, &OwnPairer::end);
    m_pairer->startLocally(m_paths.dataFolder(App::Collector), replacedToken);
}

void OwnPairer::end()
{
    if (m_pairer)
        m_pairer.release()->deleteLater(); // it is the one that is speaking
    m_lock.unlock();
}

} // namespace highraven
