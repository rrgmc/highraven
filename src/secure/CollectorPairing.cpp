#include "secure/CollectorPairing.h"

#include "secure/Hex.h"
#include "secure/PairingNumber.h"
#include "secure/ShownName.h"

#include <algorithm>
#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

CollectorPairing::Answer failure(int status, QLatin1StringView code, const QString &message)
{
    return {status, {{"error"_L1, code}, {"message"_L1, message}}};
}

CollectorPairing::Answer malformed()
{
    return failure(400, "bad_request"_L1, u"the pairing message is malformed"_s);
}

std::optional<QByteArray> bytesAt(const QJsonObject &message, QLatin1StringView key)
{
    return fromHex(message.value(key).toString(), kPairingRandomSize);
}

} // namespace

CollectorPairing::CollectorPairing(const Fingerprint &own, const QString &name, Store store,
                                   RandomSource random)
    : m_own(own), m_name(toShownName(name)), m_store(std::move(store)), m_random(std::move(random))
{
}

void CollectorPairing::open(Time now)
{
    tick(now);
    endSession("expired");
    m_openUntil = now + kOpenFor;
    m_tries = 0;
}

void CollectorPairing::close(Time now)
{
    tick(now);
    if (m_openUntil)
        closeBecause(WhyClosed::ByUser);
    endSession("refused");
}

bool CollectorPairing::isOpen(Time now)
{
    tick(now);
    return m_openUntil && m_tries < kTries;
}

std::chrono::milliseconds CollectorPairing::remaining(Time now)
{
    tick(now);
    if (!m_openUntil)
        return {};
    return std::chrono::ceil<std::chrono::milliseconds>(*m_openUntil - now);
}

std::optional<CollectorPairing::Request> CollectorPairing::request(Time now)
{
    tick(now);
    if (!m_session || (m_session->phase != Phase::Shown && m_session->phase != Phase::Allowed))
        return std::nullopt;
    return Request{m_session->id,
                   m_session->machine,
                   m_session->number,
                   m_session->phase == Phase::Allowed,
                   m_session->asksSecondary,
                   m_session->isViewer};
}

bool CollectorPairing::allow(const QString &id, Time now, bool secondary)
{
    tick(now);
    if (!m_session || m_session->id != id || m_session->phase != Phase::Shown)
        return false;
    m_session->phase = Phase::Allowed;
    m_session->isSecondary = secondary && m_session->asksSecondary;
    m_session->allowed = now;
    // One opening pairs one machine.
    closeBecause(WhyClosed::Paired);
    return true;
}

bool CollectorPairing::refuse(const QString &id, Time now)
{
    tick(now);
    if (!m_session || m_session->id != id || m_session->phase == Phase::Collected)
        return false;
    endSession("refused");
    return true;
}

void CollectorPairing::tick(Time now)
{
    if (m_openUntil && now >= *m_openUntil) {
        closeBecause(WhyClosed::Expired);
        if (m_session && m_session->phase < Phase::Allowed)
            endSession("expired");
    }
    if (!m_session)
        return;
    const bool isLate =
        (m_session->phase == Phase::Committed && now >= m_session->started + kRevealWithin) ||
        (m_session->phase < Phase::Collected && now >= m_session->lastHeard + kQuietFor) ||
        (m_session->phase >= Phase::Allowed && now >= m_session->allowed + kCollectWithin);
    if (isLate)
        endSession("expired");
}

CollectorPairing::Answer CollectorPairing::handle(const QJsonObject &message, bool isFromHere,
                                                  Time now)
{
    tick(now);
    const QString step = message.value("step"_L1).toString();
    if (step == "start"_L1 || step == "local"_L1) {
        if (message.value("version"_L1).toInt() != kPairingVersion) {
            Answer answer =
                failure(426, "protocol_version"_L1, u"this collector pairs in another version"_s);
            answer.body.insert("version"_L1, kPairingVersion);
            return answer;
        }
        // Never taken for a machine, which would get more than it asks for. A viewer is not on
        // this computer, so it does not pair by the secret either.
        if (const QJsonValue kind = message.value("kind"_L1);
            !kind.isUndefined() && (kind != QJsonValue("viewer"_L1) || step == "local"_L1)) {
            return failure(
                400, "unknown_kind"_L1,
                u"this collector does not pair this kind of app: \"kind\" is \"viewer\", "
                "or left out for a computer"_s);
        }
        return step == "start"_L1 ? start(message, now) : pairLocally(message, isFromHere);
    }

    const QString id = message.value("id"_L1).toString();
    if (!m_session || m_session->id != id)
        return over(id);
    m_session->lastHeard = now;
    if (step == "reveal"_L1)
        return reveal(message);
    if (step == "status"_L1) {
        if (m_session->phase == Phase::Committed)
            return malformed();
        const bool isWaiting = m_session->phase == Phase::Shown;
        return {200, {{"state"_L1, isWaiting ? "waiting"_L1 : "allowed"_L1}}};
    }
    if (step == "collect"_L1)
        return collect(message);
    if (step == "cancel"_L1) {
        endSession("cancelled");
        return {};
    }
    return malformed();
}

CollectorPairing::Answer CollectorPairing::start(const QJsonObject &message, Time now)
{
    const QString machine = message.value("name"_L1).toString();
    const std::optional<QByteArray> machineKey = bytesAt(message, "machine_key"_L1);
    const std::optional<QByteArray> commitment = bytesAt(message, "commitment"_L1);
    if (!isShownName(machine) || !machineKey || !commitment)
        return malformed();
    if (!m_openUntil)
        return failure(403, "pairing_closed"_L1, u"the collector is not open for pairing"_s);
    if (m_session)
        return failure(409, "pairing_busy"_L1, u"the collector is pairing another machine"_s);

    // Counted here, where it costs the chance: with the answer, a program in between already knows
    // the number that this side will show, and can leave before anybody sees it.
    ++m_tries;
    Session session;
    session.id = toHex(m_random(16));
    session.machine = machine;
    session.machineKey = *machineKey;
    session.commitment = *commitment;
    session.isViewer = message.contains("kind"_L1); // handle() took no other
    // A viewer has no collector that could copy anything.
    session.asksSecondary = !session.isViewer && message.value("secondary"_L1).toBool();
    session.collectorRandom = m_random(kPairingRandomSize);
    session.started = now;
    session.lastHeard = now;
    m_session = session;
    return {200,
            {{"id"_L1, session.id},
             {"name"_L1, m_name},
             {"random"_L1, toHex(session.collectorRandom)}}};
}

CollectorPairing::Answer CollectorPairing::reveal(const QJsonObject &message)
{
    const std::optional<QByteArray> random = bytesAt(message, "random"_L1);
    if (!random)
        return malformed();
    Session &session = *m_session;
    if (session.phase != Phase::Committed) {
        // The same once more is a message that was sent again. Any other came too late.
        return *random == session.machineRandom ? Answer{200, {{"state"_L1, "waiting"_L1}}}
                                                : malformed();
    }
    if (!isSameSecret(pairingCommitment(session.machine, session.machineKey, *random),
                      session.commitment)) {
        const QString id = session.id;
        endSession("failed");
        return over(id);
    }
    session.machineRandom = *random;
    session.number = pairingNumber({m_own, m_name, session.machine, session.machineKey,
                                    session.machineRandom, session.collectorRandom});
    session.phase = Phase::Shown;
    return {200, {{"state"_L1, "waiting"_L1}}};
}

CollectorPairing::Answer CollectorPairing::collect(const QJsonObject &message)
{
    const std::optional<QByteArray> proof = bytesAt(message, "proof"_L1);
    if (!proof)
        return malformed();
    Session &session = *m_session;
    const QString id = session.id;
    if (!isSameSecret(machineKeyOf(*proof), session.machineKey)) {
        endSession("failed");
        return over(id);
    }
    if (session.phase < Phase::Allowed)
        return failure(409, "pairing_waiting"_L1, u"nobody has allowed it yet"_s);
    if (session.phase == Phase::Allowed) {
        if (!giveTokens(session)) {
            endSession("failed");
            return failure(500, "store"_L1, u"the machine could not be stored"_s);
        }
        session.phase = Phase::Collected;
    }
    // Again for a machine that did not get the first answer, until kCollectWithin is over.
    if (session.isViewer)
        return {200, {{"viewer_token"_L1, QString::fromLatin1(session.viewerToken)}}};
    Answer answer{200,
                  {{"reporter_token"_L1, QString::fromLatin1(session.watcherToken)},
                   {"ui_token"_L1, QString::fromLatin1(session.uiToken)}}};
    if (session.isSecondary)
        answer.body.insert("collector_token"_L1, QString::fromLatin1(session.collectorToken));
    return answer;
}

bool CollectorPairing::giveTokens(Session &session)
{
    PairedMachine machine;
    machine.name = session.machine;
    if (session.isViewer) {
        session.viewerToken = newToken(TokenKind::Viewer, m_random);
        machine.viewerToken = TokenHash::of(session.viewerToken);
        return m_store(machine);
    }
    session.watcherToken = newToken(TokenKind::Watcher, m_random);
    session.uiToken = newToken(TokenKind::Ui, m_random);
    machine.watcherToken = TokenHash::of(session.watcherToken);
    machine.uiToken = TokenHash::of(session.uiToken);
    if (session.isSecondary) {
        session.collectorToken = newToken(TokenKind::Collector, m_random);
        machine.collectorToken = TokenHash::of(session.collectorToken);
    }
    return m_store(machine);
}

CollectorPairing::Answer CollectorPairing::pairLocally(const QJsonObject &message, bool isFromHere)
{
    const QString machine = message.value("name"_L1).toString();
    const std::optional<QByteArray> secret = bytesAt(message, "secret"_L1);
    if (!isShownName(machine) || !secret)
        return malformed();
    if (!isFromHere || m_localSecret.isEmpty() || !isSameSecret(*secret, m_localSecret)) {
        return failure(403, "forbidden"_L1,
                       u"only a program of the same user on the collector's machine may do this"_s);
    }
    const QByteArray watcherToken = newToken(TokenKind::Watcher, m_random);
    const QByteArray uiToken = newToken(TokenKind::Ui, m_random);
    PairedMachine own{machine, TokenHash::of(watcherToken), TokenHash::of(uiToken), true};
    own.replacedToken = message.value("replaces"_L1).toString().toLatin1();
    if (!m_store(own))
        return failure(500, "store"_L1, u"the machine could not be stored"_s);
    return {200,
            {{"name"_L1, m_name},
             {"reporter_token"_L1, QString::fromLatin1(watcherToken)},
             {"ui_token"_L1, QString::fromLatin1(uiToken)}}};
}

// The session is gone. Only the one who was in the last one learns why.
CollectorPairing::Answer CollectorPairing::over(const QString &id) const
{
    Answer answer = failure(410, "pairing_over"_L1, u"this pairing is over"_s);
    answer.body.insert("reason"_L1,
                       !id.isEmpty() && id == m_endedId ? m_endedReason : u"unknown"_s);
    return answer;
}

void CollectorPairing::endSession(const char *reason)
{
    if (!m_session)
        return;
    m_endedId = m_session->id;
    m_endedReason = QString::fromLatin1(reason);
    m_session.reset();
    if (m_openUntil && m_tries >= kTries)
        closeBecause(WhyClosed::TooManyTries);
}

void CollectorPairing::closeBecause(WhyClosed why)
{
    m_openUntil.reset();
    m_whyClosed = why;
}

} // namespace highraven
