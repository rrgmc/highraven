#include "collector/PairingDesk.h"

#include "collector/Machines.h"
#include "collector/StoreError.h"

#include <QLoggingCategory>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

QString toText(CollectorPairing::WhyClosed why)
{
    switch (why) {
    case CollectorPairing::WhyClosed::NotOpened:
        break;
    case CollectorPairing::WhyClosed::ByUser:
        return u"by_user"_s;
    case CollectorPairing::WhyClosed::Expired:
        return u"expired"_s;
    case CollectorPairing::WhyClosed::TooManyTries:
        return u"too_many_tries"_s;
    case CollectorPairing::WhyClosed::Paired:
        return u"paired"_s;
    }
    return u"not_opened"_s;
}

CollectorPairing::Time now()
{
    return CollectorPairing::Clock::now();
}

} // namespace

PairingDesk::PairingDesk(const Fingerprint &own, const QString &name, Machines &machines,
                         QObject *parent)
    : QObject(parent), m_own(own), m_pairing(own, name, [&machines](const PairedMachine &machine) {
          try {
              machines.add(machine);
              return true;
          } catch (const StoreError &error) {
              qWarning("cannot store a paired machine: %s", qPrintable(error.message()));
              return false;
          }
      })
{
    m_state.whyClosed = toText(m_pairing.whyClosed());
    m_tick.setInterval(1s);
    connect(&m_tick, &QTimer::timeout, this, [this] {
        m_pairing.tick(now());
        look();
    });
}

void PairingDesk::open()
{
    m_link = m_linkSource ? m_linkSource() : QString();
    m_pairing.open(now());
    look();
}

void PairingDesk::close()
{
    m_pairing.close(now());
    look();
}

bool PairingDesk::allow(const QString &requestId, bool secondary)
{
    const bool done = m_pairing.allow(requestId, now(), secondary);
    look();
    return done;
}

bool PairingDesk::refuse(const QString &requestId)
{
    const bool done = m_pairing.refuse(requestId, now());
    look();
    return done;
}

CollectorPairing::Answer PairingDesk::answer(const QJsonObject &message, bool isFromHere)
{
    const CollectorPairing::Answer answer = m_pairing.handle(message, isFromHere, now());
    look();
    return answer;
}

void PairingDesk::look()
{
    const CollectorPairing::Time time = now();
    PairingState state;
    state.isOpen = m_pairing.isOpen(time);
    state.secondsLeft = static_cast<int>(
        std::chrono::ceil<std::chrono::seconds>(m_pairing.remaining(time)).count());
    if (const auto request = m_pairing.request(time))
        state.request = {request->id,        request->machine,       request->number,
                         request->isAllowed, request->asksSecondary, request->isViewer};
    if (state.isOpen)
        state.link = m_link;
    else
        state.whyClosed = toText(m_pairing.whyClosed());
    // A machine that was allowed may still collect its tokens after the five minutes.
    if (state.isOpen || !state.request.id.isEmpty())
        m_tick.start();
    else
        m_tick.stop();
    if (state == m_state)
        return;
    m_state = state;
    emit changed();
}

} // namespace highraven
