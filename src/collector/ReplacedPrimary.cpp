#include "collector/ReplacedPrimary.h"

#include "paired/PrimaryRequest.h"

#include <QJsonObject>
#include <QLoggingCategory>

#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

QLatin1StringView textOf(ReplacedPrimary::State state)
{
    using State = ReplacedPrimary::State;
    switch (state) {
    case State::Looking:
        return "looking"_L1;
    case State::NoToken:
        return "no_token"_L1;
    case State::Asked:
        return "asked"_L1;
    case State::Told:
        return "told"_L1;
    case State::Other:
        return "other"_L1;
    case State::Refused:
        return "refused"_L1;
    case State::Over:
        return "over"_L1;
    }
    return "looking"_L1;
}

} // namespace

ReplacedPrimary::ReplacedPrimary(const AppPaths &paths,
                                 const CollectorConfig::Replacement &replaces,
                                 const Fingerprint &own, Clock clock, Timing timing,
                                 QObject *parent)
    : QObject(parent),
      m_paths(paths),
      m_replaces(replaces),
      m_own(own),
      m_clock(std::move(clock)),
      m_timing(std::move(timing)),
      m_list(paths),
      m_search(paths)
{
    m_search.setWait(m_timing.link.searchFor);
    m_search.setPauses(m_timing.link.firstSearchPause, m_timing.link.lastSearchPause);
    m_next.setSingleShot(true);
    m_next.callOnTimeout(this, [this] {
        if (!m_link)
            readList();
        else if (m_link->isAnswering())
            tell();
        else
            m_link->lookNow();
    });
}

ReplacedPrimary::~ReplacedPrimary()
{
    if (PinnedReply *reply = m_reply) {
        reply->disconnect(this);
        reply->abort();
    }
    m_link.reset();
}

void ReplacedPrimary::start()
{
    readList();
}

bool ReplacedPrimary::isOver() const
{
    return m_clock() - m_replaces.since >= m_timing.lookFor;
}

QJsonObject ReplacedPrimary::status() const
{
    QJsonObject status{{"name"_L1, m_replaces.name}, {"state"_L1, textOf(m_state)}};
    if (!m_why.isEmpty())
        status.insert("error"_L1, m_why);
    if (!m_other.isEmpty())
        status.insert("other"_L1, m_other);
    return status;
}

void ReplacedPrimary::readList()
{
    if (isOver()) {
        end(State::Over);
        return;
    }
    QString error;
    const auto content = m_list.load(&error);
    const KnownCollector *known = content ? content->find(m_replaces.fingerprint) : nullptr;
    if (!known || known->collectorToken.isEmpty()) {
        // It may come, as the list is changed by others.
        setState(State::NoToken,
                 content ? u"this computer has no token of \"%1\" for its collector"_s.arg(
                               m_replaces.name)
                         : error);
        m_next.start(m_timing.askEvery);
        return;
    }
    m_link = std::make_unique<CollectorLink>(*known, TokenKind::Collector, m_search, m_timing.link);
    connect(m_link.get(), &CollectorLink::stateChanged, this, [this] {
        switch (m_link->state()) {
        case CollectorLink::State::Answering:
            if (!m_reply && !m_next.isActive())
                tell();
            return;
        case CollectorLink::State::Removed:
        case CollectorLink::State::Refused:
            // A token that was taken back cannot tell it (docs/protocol.md, "A secondary that was
            // taken back").
            end(State::Refused,
                u"\"%1\" does not take the token of this collector"_s.arg(m_replaces.name));
            return;
        case CollectorLink::State::Looking:
        case CollectorLink::State::Silent:
            return;
        }
    });
    setState(State::Looking);
    m_link->start();
}

void ReplacedPrimary::tell()
{
    if (m_reply || !m_link)
        return;
    if (isOver()) {
        end(State::Over);
        return;
    }
    m_reply = m_link->client().send("POST", "/machines/this/primary",
                                    QJsonObject{{"since"_L1, timeToText(m_replaces.since)}},
                                    m_timing.answerLimit);
    connect(m_reply, &PinnedReply::finished, this, &ReplacedPrimary::heard);
}

void ReplacedPrimary::heard(const PinnedAnswer &answer)
{
    m_reply = nullptr;
    if (answer.result != PinnedAnswer::Result::Answered) {
        m_link->lookNow();
        m_next.start(m_timing.askEvery);
        return;
    }
    const QJsonObject json = answer.json().value_or(QJsonObject());
    const QString code = json.value("error"_L1).toString();
    if (answer.status == 401) {
        m_link->lookNow(); // which says whether it was taken back
        m_next.start(m_timing.askEvery);
        return;
    }
    if (answer.status == 404) {
        end(State::Refused, u"\"%1\" is too old to step down"_s.arg(m_replaces.name));
        return;
    }
    const auto state = answer.status == 200 ? StepDownAnswer::fromJson(json) : std::nullopt;
    if (!state) {
        // Such as a collector that has not named itself to it yet, or one that is a secondary of
        // another one meanwhile: it may change.
        setState(State::Looking,
                 u"\"%1\" answered %2 %3"_s.arg(m_replaces.name).arg(answer.status).arg(code));
        m_next.start(m_timing.askEvery);
        return;
    }
    if (state->state != StepDownAnswer::State::SteppedDown) {
        setState(State::Asked);
        m_next.start(m_timing.askEvery);
        return;
    }
    if (state->primary->id == m_own) {
        qInfo("\"%s\" has stepped down for this collector", qPrintable(m_replaces.name));
        end(State::Told);
        return;
    }
    // Two that took its place: the other one is first by the rule (docs/protocol.md, "Two
    // secondaries that both became the primary").
    m_other = state->primary->name;
    qWarning("\"%s\" names \"%s\" in its place, not this collector", qPrintable(m_replaces.name),
             qPrintable(m_other));
    end(State::Other);
}

void ReplacedPrimary::end(State state, const QString &why)
{
    m_next.stop();
    if (m_link)
        m_link->setPaused(true);
    setState(state, why);
}

void ReplacedPrimary::setState(State state, const QString &why)
{
    if (state == m_state && why == m_why)
        return;
    m_state = state;
    m_why = why;
    emit stateChanged();
}

} // namespace highraven
