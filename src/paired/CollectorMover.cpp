#include "paired/CollectorMover.h"

#include "paired/CollectorLink.h"
#include "paired/CollectorSearch.h"
#include "paired/CollectorWatch.h"
#include "platform/core/SteadyClock.h"
#include "protocol/ProtocolVersion.h"
#include "secure/PinnedClient.h"
#include "secure/SecureRandom.h"

#include <QJsonArray>
#include <QLoggingCategory>

#include <algorithm>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

// The rule for two new primaries: the earlier `since`, and then the smaller key. Both sides decide
// alike from the same two values.
bool isFirst(const CollectorMover::Claim &a, const CollectorMover::Claim &b)
{
    if (a.since != b.since)
        return a.since < b.since;
    return a.to.id.toString() < b.to.id.toString();
}

const KnownCollector *inList(const CollectorWatch &watch, const Fingerprint &id)
{
    const CollectorLink *link = watch.link(id);
    return link ? &link->collector() : nullptr;
}

void addPlace(QList<HostPort> &places, const HostPort &place)
{
    if (!place.host.isEmpty() && place.port != 0 && !places.contains(place))
        places.append(place);
}

} // namespace

CollectorMover::CollectorMover(CollectorWatch &watch, const QString &machine,
                               const Options &options, QObject *parent)
    : QObject(parent), m_watch(watch), m_machine(machine), m_options(options)
{
    m_check.setInterval(options.checkEvery);
    connect(&m_check, &QTimer::timeout, this, &CollectorMover::reconsider);
    m_soon.setSingleShot(true);
    connect(&m_soon, &QTimer::timeout, this, &CollectorMover::reconsider);
    for (const auto signal : {&CollectorWatch::stateChanged, &CollectorWatch::listChanged,
                              &CollectorWatch::movesChanged})
        connect(&watch, signal, this, &CollectorMover::reconsiderSoon);
    connect(&watch.search(), &CollectorSearch::finished, this,
            [this](const QList<FoundCollector> &found) {
                if (found == m_found)
                    return;
                m_found = found;
                for (auto it = m_claims.keyBegin(); it != m_claims.keyEnd(); ++it)
                    m_lookAgain.insert(*it);
                for (const Old &old : olds())
                    m_lookAgain.insert(old.link->id().toString());
                reconsiderSoon();
            });
}

CollectorMover::~CollectorMover()
{
    for (const QPointer<PinnedClient> &client : std::as_const(m_clients)) {
        if (client)
            client->stopTelling(this);
    }
}

void CollectorMover::start()
{
    m_started = true;
    m_check.start();
    reconsiderSoon();
}

void CollectorMover::reconsiderSoon()
{
    if (m_started && !m_soon.isActive())
        m_soon.start(0);
}

QList<CollectorMover::Old> CollectorMover::olds() const
{
    QList<Old> olds;
    for (const auto &link : m_watch.links()) {
        const KnownCollector &known = link->collector();
        Old old{link.get(), {}, false};
        if (link->movedTo()) {
            // Its own word now, which takes the place of its list.
            old.candidates = {*link->movedTo()};
            old.mayOffer = true;
        } else if (m_watch.isSilent(known.id)) {
            old.candidates = known.successors.successors;
            old.mayOffer = true;
        }
        // A yes that was given: Make This the Primary gives it for the collector of this computer,
        // which is no stranger.
        for (const PairedList::Moving &yes : m_watch.moving()) {
            const KnownCollector *to = inList(m_watch, yes.to);
            if (yes.from == known.id && to && to->isLocal &&
                std::ranges::find(old.candidates, yes.to, &Successor::id) == old.candidates.end())
                old.candidates.append({to->name, to->id});
        }
        old.candidates.removeIf([&known](const Successor &one) { return one.id == known.id; });
        if (!old.candidates.isEmpty())
            olds.append(old);
    }
    return olds;
}

QList<HostPort> CollectorMover::placesOf(const Old &old, const Fingerprint &candidate) const
{
    QList<HostPort> places;
    if (const KnownCollector *known = inList(m_watch, candidate)) {
        if (known->last)
            addPlace(places, *known->last);
        for (const HostPort &place : known->byHand)
            addPlace(places, place);
    }
    for (const FoundCollector &found : m_found) {
        if (found.answer.fingerprint == candidate)
            addPlace(places, {found.address.toString(), found.answer.port});
    }
    // Where the old one was: the collector may have moved to another computer at that name.
    const KnownCollector &from = old.link->collector();
    if (from.last)
        addPlace(places, *from.last);
    for (const HostPort &place : from.byHand)
        addPlace(places, place);
    for (const HostPort &place : m_typed)
        addPlace(places, place);
    return places;
}

void CollectorMover::reconsider()
{
    forgetOldAside();
    const QList<Old> now = olds();
    bool isChanged = false;
    // While one answers as before, no claim of another is kept, let alone shown.
    const QList<QString> claimed = m_claims.keys();
    for (const QString &from : claimed) {
        const bool isOld = std::ranges::any_of(
            now, [&from](const Old &old) { return old.link->id().toString() == from; });
        if (!isOld) {
            m_claims.remove(from);
            isChanged = true;
        }
    }
    const auto time = SteadyClock::now();
    bool mustSearch = false;
    for (const Old &old : now) {
        const QString from = old.link->id().toString();
        const auto looked = m_looked.constFind(from);
        if (!m_looks.contains(from) && (m_lookAgain.contains(from) || looked == m_looked.cend() ||
                                        time - *looked >= m_options.lookEvery))
            look(old);
        // Discovery finds those that are not on the list, at most once a minute.
        mustSearch = mustSearch || std::ranges::any_of(old.candidates, [this](const auto &one) {
                         return !inList(m_watch, one.id);
                     });
    }
    if (mustSearch)
        m_watch.search().ask();
    if (isChanged)
        emit offersChanged();
    perform();
}

void CollectorMover::look(const Old &old)
{
    const Fingerprint from = old.link->id();
    const QString key = from.toString();
    m_lookAgain.remove(key);
    m_looked.insert(key, SteadyClock::now());
    Look &look = m_looks[key];
    for (const Successor &candidate : old.candidates) {
        for (const HostPort &place : placesOf(old, candidate.id)) {
            auto *client = new PinnedClient(candidate.id, this);
            client->setAddress(place.host, place.port);
            client->setHeader(kProtocolHeader, QByteArray::number(protocolVersion()));
            m_clients.append(client);
            const Claim claim{from, old.link->name(), candidate, place, {}, {}};
            ++look.waiting;
            connect(client->send("GET", "/healthz", {}, m_options.answerLimit),
                    &PinnedReply::finished, this,
                    [this, client, claim](const PinnedAnswer &answer) {
                        m_clients.removeAll(client);
                        client->deleteLater();
                        heard(claim.from, claim, answer);
                    });
        }
    }
    if (look.waiting == 0)
        lookEnded(from);
}

void CollectorMover::heard(const Fingerprint &from, const Claim &asked, const PinnedAnswer &answer)
{
    const auto look = m_looks.find(from.toString());
    if (look == m_looks.end())
        return;
    --look->waiting;
    // Only its own key gets this far.
    const QJsonObject replaces =
        answer.status == 200 && answer.result == PinnedAnswer::Result::Answered
            ? answer.json().value_or(QJsonObject())["replaces"_L1].toObject()
            : QJsonObject();
    const auto replaced = Fingerprint::fromString(replaces["fingerprint"_L1].toString());
    const QDateTime since = QDateTime::fromString(replaces["since"_L1].toString(), Qt::ISODate);
    // Home, or the one that this computer moved away from to Home, when Home stepped down in turn.
    const bool isOfFrom = replaced && (*replaced == from ||
                                       std::ranges::any_of(m_watch.moved(), [&](const auto &one) {
                                           return one.collector.id == *replaced && one.to == from;
                                       }));
    const bool isNew = std::ranges::none_of(
        look->found, [&asked](const Claim &one) { return one.to.id == asked.to.id; });
    if (isOfFrom && since.isValid() && isNew) {
        Claim claim = asked;
        claim.since = since;
        claim.replaces = *replaced;
        look->found.append(claim);
    }
    if (look->waiting == 0)
        lookEnded(from);
}

void CollectorMover::lookEnded(const Fingerprint &from)
{
    const QString key = from.toString();
    QList<Claim> found = m_looks.take(key).found;
    std::ranges::sort(found, isFirst);
    const bool isStill =
        std::ranges::any_of(olds(), [&from](const Old &old) { return old.link->id() == from; });
    if (!isStill)
        found.clear();
    const QList<Claim> before = m_claims.value(key);
    if (found.isEmpty())
        m_claims.remove(key);
    else
        m_claims.insert(key, found);
    if (found != before)
        emit offersChanged();
    if (m_looks.isEmpty())
        emit looked();
    perform();
}

QList<CollectorMover::Offer> CollectorMover::offers() const
{
    QList<Offer> offers;
    for (const Old &old : olds()) {
        const Fingerprint from = old.link->id();
        const QList<Claim> claims = m_claims.value(from.toString());
        const bool hasYes = std::ranges::any_of(
            m_watch.moving(), [&from](const PairedList::Moving &one) { return one.from == from; });
        if (old.mayOffer && !claims.isEmpty() && !hasYes)
            offers.append({claims.first(), claims.mid(1)});
    }
    return offers;
}

bool CollectorMover::accept(const Fingerprint &from, const Fingerprint &to, QString *error)
{
    const QByteArray key = secureRandom(32).toHex();
    const bool done = m_watch.change(
        [&](PairedList::Content &content) {
            if (!content.find(from))
                return;
            content.moving.removeIf([&from](const auto &one) { return one.from == from; });
            content.moving.append({from, to, key});
        },
        error);
    if (done) {
        m_error.clear();
        reconsiderSoon();
    }
    return done;
}

void CollectorMover::lookAt(const HostPort &place)
{
    if (!m_typed.contains(place))
        m_typed.append(place);
    lookNow();
}

void CollectorMover::lookNow()
{
    for (const Old &old : olds())
        m_lookAgain.insert(old.link->id().toString());
    if (m_started)
        reconsider(); // so that isLooking() says at once whether there is anything to wait for
}

void CollectorMover::perform()
{
    if (m_isSending)
        return;
    for (const PairedList::Moving &yes : m_watch.moving()) {
        if (!m_watch.link(yes.from)) {
            dropYes(yes.from); // another program moved it, or took it off the list
            return;
        }
        const QList<Claim> claims = m_claims.value(yes.from.toString());
        const auto claim =
            std::ranges::find(claims, yes.to, [](const Claim &one) { return one.to.id; });
        if (claim != claims.end()) {
            send(*claim, yes);
            return;
        }
    }
}

void CollectorMover::send(const Claim &claim, const PairedList::Moving &yes)
{
    // The tokens of the one that the new primary replaces.
    const KnownCollector *from = inList(m_watch, claim.from);
    if (claim.replaces != claim.from) {
        const auto aside = std::ranges::find_if(m_watch.moved(), [&claim](const auto &one) {
            return one.collector.id == claim.replaces;
        });
        from = aside == m_watch.moved().end() ? nullptr : &aside->collector;
    }
    if (!from)
        return;
    const KnownCollector *there = inList(m_watch, claim.to.id);
    QJsonObject body{{"version"_L1, 1},
                     {"replaces"_L1, claim.replaces.toString()},
                     {"name"_L1, m_machine},
                     {"reporter_token"_L1, QString::fromLatin1(from->watcherToken)},
                     {"ui_token"_L1, QString::fromLatin1(from->uiToken)},
                     {"key"_L1, QString::fromLatin1(yes.key)}};
    // Its collector copied from the old one, and copies from the new one from then on, unless it
    // is the new one.
    if (!from->collectorToken.isEmpty() && !(there && there->isLocal))
        body.insert("secondary"_L1, true);
    if (there)
        body.insert("paired_ui_token"_L1, QString::fromLatin1(there->uiToken));
    QJsonArray others;
    for (const Claim &other : m_claims.value(claim.from.toString())) {
        if (other.to.id != claim.to.id)
            others.append(QJsonObject{{"name"_L1, other.to.name},
                                      {"fingerprint"_L1, other.to.id.toString()},
                                      {"since"_L1, other.since.toString(Qt::ISODateWithMs)}});
    }
    if (!others.isEmpty())
        body.insert("others"_L1, others);

    m_isSending = true;
    auto *client = new PinnedClient(claim.to.id, this);
    client->setAddress(claim.place.host, claim.place.port);
    m_clients.append(client);
    connect(client->send("POST", "/move", body, m_options.answerLimit), &PinnedReply::finished,
            this, [this, client, claim](const PinnedAnswer &answer) {
                m_clients.removeAll(client);
                client->deleteLater();
                m_isSending = false;
                answered(claim, answer);
            });
}

void CollectorMover::answered(const Claim &claim, const PinnedAnswer &answer)
{
    const QJsonObject json = answer.json().value_or(QJsonObject());
    if (answer.result != PinnedAnswer::Result::Answered ||
        (answer.status != 200 && answer.status != 400 && answer.status != 403 &&
         answer.status != 404 && answer.status != 409 && answer.status != 426)) {
        // Tried again with the same key: the answer may have been lost.
        m_error = answer.result == PinnedAnswer::Result::Answered
                      ? json.value("message"_L1).toString()
                      : answer.error;
        qInfo("cannot move to %s yet: %s", qPrintable(claim.to.name), qPrintable(m_error));
        return;
    }
    if (answer.status != 200) {
        m_error = json.value("error"_L1) == "moved_already"_L1
                      ? tr("%1 says that this computer has moved there already: pair with it "
                           "again")
                            .arg(claim.to.name)
                      : tr("%1 refused the move: %2")
                            .arg(claim.to.name, json.value("message"_L1).toString());
        qWarning("%s", qPrintable(m_error));
        dropYes(claim.from);
        emit failed(claim.fromName, m_error);
        return;
    }
    KnownCollector next;
    next.id = claim.to.id;
    next.name = claim.to.name;
    next.last = claim.place;
    next.watcherToken = json.value("reporter_token"_L1).toString().toLatin1();
    next.uiToken = json.value("ui_token"_L1).toString().toLatin1();
    next.collectorToken = json.value("collector_token"_L1).toString().toLatin1();
    const bool isPaired = json.value("paired_already"_L1).toBool() && inList(m_watch, next.id);
    if (!isPaired && (next.watcherToken.isEmpty() || next.uiToken.isEmpty())) {
        m_error = tr("%1 gave no tokens").arg(claim.to.name);
        return;
    }
    QString error;
    const bool done = m_watch.change(
        [&](PairedList::Content &content) {
            content.moveTo(claim.from, next, QDateTime::currentDateTimeUtc());
        },
        &error);
    if (!done) {
        // The same key gets the same answer for a while.
        m_error = error;
        qWarning("cannot note the move to %s: %s", qPrintable(claim.to.name), qPrintable(error));
        return;
    }
    m_error.clear();
    m_claims.remove(claim.from.toString());
    qInfo("moved from %s to %s", qPrintable(claim.fromName), qPrintable(claim.to.name));
    emit offersChanged();
    emit moved(claim.fromName, claim.to.name);
}

void CollectorMover::dropYes(const Fingerprint &from)
{
    QString error;
    if (!m_watch.change(
            [&from](PairedList::Content &content) {
                content.moving.removeIf([&from](const auto &one) { return one.from == from; });
            },
            &error))
        qWarning("cannot change the list of collectors: %s", qPrintable(error));
}

void CollectorMover::forgetOldAside()
{
    const QDateTime oldest =
        QDateTime::currentDateTimeUtc().addMSecs(-qint64(m_options.keepAside.count()));
    const bool hasOld = std::ranges::any_of(m_watch.moved(),
                                            [&oldest](const auto &one) { return one.at < oldest; });
    if (!hasOld)
        return;
    QString error;
    if (!m_watch.change(
            [&oldest](PairedList::Content &content) {
                content.moved.removeIf([&oldest](const auto &one) { return one.at < oldest; });
            },
            &error))
        qWarning("cannot change the list of collectors: %s", qPrintable(error));
}

QJsonObject CollectorMover::status() const
{
    const auto claimJson = [](const Claim &claim) {
        return QJsonObject{{"from"_L1, claim.fromName},
                           {"from_fingerprint"_L1, claim.from.toString()},
                           {"to"_L1, claim.to.name},
                           {"to_fingerprint"_L1, claim.to.id.toString()},
                           {"since"_L1, claim.since.toString(Qt::ISODateWithMs)}};
    };
    QJsonArray offers;
    for (const Offer &offer : this->offers()) {
        QJsonObject json = claimJson(offer.claim);
        QJsonArray others;
        for (const Claim &other : offer.others)
            others.append(claimJson(other));
        if (!others.isEmpty())
            json.insert("others"_L1, others);
        offers.append(json);
    }
    QJsonArray waiting;
    for (const PairedList::Moving &yes : m_watch.moving()) {
        const CollectorLink *from = m_watch.link(yes.from);
        waiting.append(QJsonObject{{"from"_L1, from ? from->name() : yes.from.toString()},
                                   {"to_fingerprint"_L1, yes.to.toString()}});
    }
    QJsonObject status{{"offers"_L1, offers}, {"moving"_L1, waiting}};
    if (!m_error.isEmpty())
        status.insert("error"_L1, m_error);
    return status;
}

} // namespace highraven
