#include "paired/CollectorLink.h"

#include "paired/CollectorSearch.h"
#include "protocol/ProtocolVersion.h"
#include "secure/ShownName.h"

#include <algorithm>
#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// A collector writes something on each stream at least every 25 s.
constexpr std::chrono::seconds kStreamAlive{30};

} // namespace

CollectorLink::CollectorLink(const KnownCollector &collector, TokenKind kind,
                             CollectorSearch &search, const Timing &timing, QObject *parent)
    : QObject(parent),
      m_collector(collector),
      m_kind(kind),
      m_search(search),
      m_timing(timing),
      m_client(collector.id),
      m_pause(timing.firstPause)
{
    m_client.setHeader(kProtocolHeader, QByteArray::number(protocolVersion()));
    m_client.setToken(collector.token(kind));
    if (collector.last)
        m_client.setAddress(collector.last->host, collector.last->port);
    m_next.setSingleShot(true);
    connect(&m_next, &QTimer::timeout, this, &CollectorLink::look);
    connect(&search, &CollectorSearch::finished, this, [this](const QList<FoundCollector> &found) {
        QList<HostPort> places;
        for (const FoundCollector &one : found) {
            if (one.answer.fingerprint == id())
                places.append({one.address.toString(), one.answer.port});
        }
        takeFound(places);
    });
}

CollectorLink::~CollectorLink()
{
    m_client.stopTelling(this);
    for (const Probe &probe : m_probes)
        probe.client->stopTelling(this);
}

void CollectorLink::start()
{
    if (!m_isPaused)
        m_next.start(0);
}

void CollectorLink::lookNow()
{
    m_pause = m_timing.firstPause;
    if (!m_isPaused && m_probes.empty() && !m_isSearching) // else it is looking
        m_next.start(0);
}

void CollectorLink::setPaused(bool paused)
{
    if (std::exchange(m_isPaused, paused) == paused)
        return;
    if (!paused) {
        lookNow();
        return;
    }
    m_next.stop();
    dropProbes();
    m_isSearching = false;
    setState(State::Looking);
}

void CollectorLink::update(const KnownCollector &collector)
{
    // While it answers, this program knows its place best. Else another one may have found it.
    const auto place = isAnswering() ? m_collector.last : collector.last;
    const bool isOther = collector.token(m_kind) != m_collector.token(m_kind) ||
                         collector.byHand != m_collector.byHand || place != m_collector.last;
    const bool isRenamed = collector.name != m_collector.name;
    m_collector = collector;
    m_collector.last = place;
    m_client.setToken(collector.token(m_kind));
    if (isOther) {
        dropProbes(); // they carry the old token
        m_isSearching = false;
        lookNow();
    }
    if (isRenamed)
        emit stateChanged();
}

void CollectorLink::look()
{
    m_tried.clear();
    m_lookError.clear();
    m_isOthersOff = false;
    QList<HostPort> places;
    if (m_collector.last)
        places.append(*m_collector.last);
    // As long as it answers there, nowhere else.
    if (!isAnswering() || !m_collector.last)
        places.append(m_collector.byHand);
    tryAt(places);
}

void CollectorLink::tryAt(const QList<HostPort> &places)
{
    for (const HostPort &place : places) {
        if (m_tried.contains(place))
            continue;
        m_tried.append(place);
        m_left.append(place);
    }
    tryNext();
    if (m_waiting > 0)
        return;
    if (isAnswering()) {
        // A new connection was turned away, and one that is open still speaks: strangers take all
        // its room just now. One that is frozen gives no answer at all, which is something else.
        if (m_lookResult == PinnedAnswer::Result::Unreachable &&
            m_client.hasLiveStream(kStreamAlive)) {
            dropProbes();
            m_next.start(m_timing.firstPause);
            return;
        }
        // Where it was is nobody. Now the other addresses too, before it is called silent.
        m_state = State::Looking;
        tryAt(m_collector.byHand);
        return;
    }
    if (m_isSearching)
        return;
    m_isSearching = true;
    m_search.ask();
}

void CollectorLink::tryNext()
{
    while (m_waiting < kMostProbes && !m_left.isEmpty()) {
        const HostPort place = m_left.takeFirst();
        auto client = std::make_unique<PinnedClient>(id());
        client->setHeader(kProtocolHeader, QByteArray::number(protocolVersion()));
        client->setToken(m_collector.token(m_kind));
        client->setAddress(place.host, place.port);
        ++m_waiting;
        connect(client->send("GET", "/healthz", {}, m_timing.answerLimit), &PinnedReply::finished,
                this, [this, place](const PinnedAnswer &answer) { heard(place, answer); });
        m_probes.push_back({std::move(client), place});
    }
}

void CollectorLink::heard(const HostPort &place, const PinnedAnswer &answer)
{
    if (m_waiting == 0) // another place was faster
        return;
    --m_waiting;
    m_lookResult = answer.result;
    // Only its own key gets this far as an answer.
    if (answer.result == PinnedAnswer::Result::Answered &&
        (answer.status == 401 ||
         (answer.status == 200 &&
          answer.json().value_or(QJsonObject()).value("app"_L1) == "highraven-collector"_L1))) {
        found(place, answer);
        return;
    }
    // Its own key, which takes no other computers now: that says more than anything else.
    if (answer.result == PinnedAnswer::Result::Answered && answer.status == 503 &&
        answer.json().value_or(QJsonObject()).value("error"_L1) == "others_off"_L1) {
        m_isOthersOff = true;
        m_lookError =
            u"%1 is a secondary that takes no other computers now"_s.arg(place.toString());
    } else if (!m_isOthersOff &&
               (m_lookError.isEmpty() || answer.result == PinnedAnswer::Result::WrongServer)) {
        // Another collector at the old address says more than one that is off.
        m_lookError = answer.result == PinnedAnswer::Result::WrongServer
                          ? u"another program or collector is at %1 now"_s.arg(place.toString())
                      : answer.result == PinnedAnswer::Result::Answered
                          ? u"%1 answered %2"_s.arg(place.toString()).arg(answer.status)
                          : u"%1: %2"_s.arg(place.toString(), answer.error);
    }
    tryNext();
    if (m_waiting > 0)
        return;
    if (m_isSearching) {
        notFound();
        return;
    }
    tryAt({});
}

void CollectorLink::takeFound(const QList<HostPort> &places)
{
    if (!m_isSearching || m_waiting > 0)
        return;
    tryAt(places);
    if (m_waiting == 0)
        notFound();
}

void CollectorLink::found(const HostPort &place, const PinnedAnswer &answer)
{
    dropProbes();
    m_isSearching = false;
    m_isOthersOff = false;
    m_pause = m_timing.firstPause;
    const QJsonObject body = answer.json().value_or(QJsonObject());
    KnownCollector known = m_collector;
    known.last = place;
    if (const QString name = body.value("name"_L1).toString(); !name.isEmpty())
        known.name = toShownName(name);
    const bool isNews = known != m_collector;
    m_collector = known;
    m_client.setAddress(place.host, place.port);
    if (isNews)
        emit learned(known);
    m_refusal = answer.status == 200 ? QString() : body.value("error"_L1).toString();
    m_movedTo =
        m_refusal == "moved"_L1 ? Successor::fromJson(body.value("primary"_L1)) : std::nullopt;
    if (answer.status == 200) {
        m_next.start(m_timing.lookEvery);
        setState(State::Answering);
        // An older collector, or a token that may not ask, says nothing of them.
        m_announced = body.value("successors"_L1).toInteger(0);
        askSuccessors();
        return;
    }
    // Its user has to do something first.
    m_next.start(m_timing.lastPause);
    if (body.value("error"_L1) == "removed"_L1)
        setState(State::Removed, u"this computer was removed from the collector: pair again"_s);
    else if (m_movedTo)
        setState(State::Refused, u"%1 took its place: this computer moves there after a yes"_s.arg(
                                     m_movedTo->name));
    else
        setState(State::Refused, u"it does not know this computer's token: pair again"_s);
}

// Only Watcher keeps them in the file, so that the programs of this computer do not all ask.
void CollectorLink::askSuccessors()
{
    if (m_kind != TokenKind::Watcher || m_isAskingSuccessors ||
        m_announced <= m_collector.successors.revision)
        return;
    m_isAskingSuccessors = true;
    connect(m_client.send("GET", "/successors", {}, m_timing.answerLimit), &PinnedReply::finished,
            this, [this](const PinnedAnswer &answer) {
                m_isAskingSuccessors = false;
                const auto successors = answer.status == 200 && answer.json()
                                            ? Successors::fromJson(*answer.json())
                                            : std::nullopt;
                // Else at the next look.
                if (successors && successors->revision > m_collector.successors.revision)
                    emit learnedSuccessors(id(), *successors);
            });
}

void CollectorLink::notFound()
{
    dropProbes();
    m_isSearching = false;
    m_next.start(m_pause);
    m_pause = std::min(m_pause * 2, m_timing.lastPause);
    setState(State::Silent, m_lookError.isEmpty() ? u"it was not found"_s : m_lookError);
}

void CollectorLink::dropProbes()
{
    m_waiting = 0;
    m_left.clear();
    // One of them may be what is being answered right now.
    for (Probe &probe : m_probes) {
        probe.client->stopTelling(this);
        probe.client.release()->deleteLater();
    }
    m_probes.clear();
}

void CollectorLink::setState(State state, const QString &error)
{
    if (state == m_state && error == m_error)
        return;
    m_state = state;
    m_error = error;
    emit stateChanged();
}

} // namespace highraven
