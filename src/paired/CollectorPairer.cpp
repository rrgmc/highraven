#include "paired/CollectorPairer.h"

#include "paired/CollectorSearch.h"
#include "protocol/ProtocolVersion.h"

#include <algorithm>

namespace highraven
{

using namespace std::chrono_literals;

namespace
{

QString wordsFor(MachinePairer::Failure why, const QString &error)
{
    switch (why) {
    case MachinePairer::Failure::Unreachable:
        return CollectorPairer::tr("No collector answers there: %1").arg(error);
    case MachinePairer::Failure::WrongServer:
        return CollectorPairer::tr(
            "Another collector answered than the one that was picked. Search again.");
    case MachinePairer::Failure::NotOpen:
        return CollectorPairer::tr(
            "That collector is not open for pairing. On its computer, choose Pair a Machine, and "
            "then try again here.");
    case MachinePairer::Failure::Busy:
        return CollectorPairer::tr(
            "That collector is pairing another machine right now. Try again in a moment.");
    case MachinePairer::Failure::Refused:
        return CollectorPairer::tr("The collector's user has refused.");
    case MachinePairer::Failure::Expired:
        return CollectorPairer::tr("It took too long. Open pairing on the collector again.");
    case MachinePairer::Failure::OtherVersion:
        return CollectorPairer::tr(
            "That collector has another version of High Raven that pairs in another way. Update "
            "both computers.");
    case MachinePairer::Failure::Failed:
    case MachinePairer::Failure::Cancelled:
        break;
    }
    return CollectorPairer::tr("Pairing has failed: %1").arg(error);
}

} // namespace

CollectorPairer::CollectorPairer(const AppPaths &paths, QObject *parent)
    : QObject(parent), m_paths(paths), m_list(paths), m_seeker(paths.ports().discovery)
{
    aimAt(m_seeker, paths);
    connect(&m_seeker, &CollectorSeeker::finished, this,
            [this](const QList<FoundCollector> &answers, const QString &error) {
                QString listError;
                const auto list = m_list.load(&listError).value_or(PairedList::Content());
                emit found(candidatesOf(answers, list), error);
            });
}

CollectorPairer::~CollectorPairer()
{
    cancel();
}

QList<CollectorPairer::Candidate>
CollectorPairer::candidatesOf(const QList<FoundCollector> &answers,
                              const PairedList::Content &paired)
{
    QList<Candidate> candidates;
    for (const FoundCollector &one : answers) {
        const HostPort place{one.address.toString(), one.answer.port};
        const auto known = std::ranges::find_if(candidates, [&one](const Candidate &other) {
            return other.id == one.answer.fingerprint && other.name == one.answer.name &&
                   other.version == one.answer.version &&
                   other.secondaryOf == one.answer.secondaryOf;
        });
        if (known != candidates.end()) {
            known->isOpen = known->isOpen || one.answer.isOpenForPairing;
            known->places.append(place);
            continue;
        }
        candidates.append({one.answer.fingerprint,
                           one.answer.name,
                           one.answer.version,
                           one.answer.isOpenForPairing,
                           paired.find(one.answer.fingerprint) != nullptr,
                           {place},
                           one.answer.secondaryOf});
    }
    std::ranges::stable_sort(candidates, [](const Candidate &a, const Candidate &b) {
        if (a.isOpen != b.isOpen)
            return a.isOpen;
        return a.name.localeAwareCompare(b.name) < 0;
    });
    return candidates;
}

void CollectorPairer::seek()
{
    m_seeker.start();
}

void CollectorPairer::connectTo(const Candidate &candidate)
{
    cancel();
    m_isPairing = true;
    m_byHand.reset();
    if (candidate.places.size() == 1) {
        begin(candidate.places.first(), candidate.id);
        return;
    }
    // Which of its addresses works: side by side, as one that does not can take seconds.
    m_tried = candidate.id;
    m_left = candidate.places;
    tryNext();
}

void CollectorPairer::tryNext()
{
    while (m_waiting < kMostProbes && !m_left.isEmpty()) {
        const HostPort place = m_left.takeFirst();
        ++m_waiting;
        auto client = std::make_unique<PinnedClient>(m_tried);
        client->setAddress(place.host, place.port);
        connect(client->send("GET", "/healthz", {}, 5s), &PinnedReply::finished, this,
                [this, place](const PinnedAnswer &answer) {
                    if (m_waiting == 0) // another one was faster
                        return;
                    --m_waiting;
                    if (answer.result == PinnedAnswer::Result::Answered) {
                        m_waiting = 0;
                        m_left.clear();
                        begin(place, m_tried);
                        return;
                    }
                    tryNext();
                    if (m_waiting == 0) {
                        fail(wordsFor(answer.result == PinnedAnswer::Result::WrongServer
                                          ? MachinePairer::Failure::WrongServer
                                          : MachinePairer::Failure::Unreachable,
                                      answer.error));
                    }
                });
        m_probes.push_back(std::move(client));
    }
}

bool CollectorPairer::connectTo(const QString &address)
{
    const auto place = HostPort::parse(address, m_paths.ports().collector);
    if (!place)
        return false;
    cancel();
    m_isPairing = true;
    m_byHand = place;
    begin(*place, std::nullopt);
    return true;
}

void CollectorPairer::begin(const HostPort &place, const std::optional<Fingerprint> &claimed)
{
    m_pairer = std::make_unique<MachinePairer>(machineName(m_paths));
    m_pairer->setAsksSecondary(m_asksSecondary);
    connect(m_pairer.get(), &MachinePairer::numberReady, this, &CollectorPairer::numberReady);
    connect(m_pairer.get(), &MachinePairer::allowed, this, &CollectorPairer::allowed);
    connect(m_pairer.get(), &MachinePairer::paired, this,
            [this](const PairedCollector &collector) { store(collector, m_byHand); });
    connect(
        m_pairer.get(), &MachinePairer::failed, this,
        [this](MachinePairer::Failure why, const QString &error) { fail(wordsFor(why, error)); });
    m_pairer->start(place.host, place.port, claimed);
}

void CollectorPairer::confirm()
{
    if (m_pairer)
        m_pairer->confirm();
}

void CollectorPairer::cancel()
{
    m_isPairing = false;
    m_waiting = 0;
    m_left.clear();
    for (auto &probe : m_probes) {
        probe->stopTelling(this);       // or its end would count as an answer of the next try
        probe.release()->deleteLater(); // one may be speaking
    }
    m_probes.clear();
    if (!m_pairer)
        return;
    m_pairer->disconnect(this);
    MachinePairer *pairer = m_pairer.release();
    pairer->setParent(nullptr);
    pairer->cancel(); // tells the collector
    QTimer::singleShot(2s, pairer, &QObject::deleteLater);
}

void CollectorPairer::store(const PairedCollector &collector, const std::optional<HostPort> &byHand)
{
    KnownCollector known;
    known.id = collector.fingerprint;
    known.name = collector.name;
    known.watcherToken = collector.tokens.watcher;
    known.uiToken = collector.tokens.ui;
    known.collectorToken = collector.tokens.collector;
    known.last = HostPort{collector.host, collector.port};
    if (byHand)
        known.byHand = {*byHand};
    std::optional<KnownCollector> old;
    QString error;
    const bool done = m_list.change(
        [&](PairedList::Content &content) {
            if (const KnownCollector *before = content.find(known.id)) {
                old = *before;
                known.isLocal = before->isLocal;
            }
            content.add(known);
        },
        &error);
    if (!done) {
        fail(tr("It is paired, but that could not be stored: %1").arg(error));
        return;
    }
    m_pairer.release()->deleteLater(); // it is the one that is speaking
    if (old) {
        leave(*old, known);
        return;
    }
    m_isPairing = false;
    emit paired(known);
}

// Paired again, this computer would be on the collector's list twice. The old tokens take the old
// entry off it, when they still work. The pairing is only over after that, as a command ends then.
void CollectorPairer::leave(const KnownCollector &old, const KnownCollector &now)
{
    auto client = std::make_unique<PinnedClient>(now.id);
    client->setAddress(now.last->host, now.last->port);
    client->setHeader(kProtocolHeader, QByteArray::number(protocolVersion()));
    client->setToken(old.uiToken);
    connect(client->send("DELETE", "/machines/this", {}, 5s), &PinnedReply::finished, this,
            [this, now] {
                m_isPairing = false;
                emit paired(now);
            });
    m_probes.push_back(std::move(client));
}

void CollectorPairer::fail(const QString &why)
{
    m_isPairing = false;
    if (m_pairer)
        m_pairer.release()->deleteLater();
    emit failed(why);
}

} // namespace highraven
