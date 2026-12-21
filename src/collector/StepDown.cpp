#include "collector/StepDown.h"

#include "collector/Board.h"
#include "collector/Machines.h"

#include <QJsonArray>
#include <QLoggingCategory>

#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

Successor successorOf(const CollectorConfig::Replacement &replacement)
{
    return {replacement.name, replacement.fingerprint};
}

} // namespace

QJsonObject StepDown::State::toJson() const
{
    switch (kind) {
    case Kind::Asked:
        return {{"state"_L1, "asked"_L1}};
    case Kind::Refused:
        return {{"state"_L1, "refused"_L1}};
    case Kind::SteppedDown:
        break;
    }
    QJsonObject json{{"state"_L1, "stepped_down"_L1}};
    if (primary)
        json.insert("primary"_L1, primary->toJson());
    if (revision > 0)
        json.insert("revision"_L1, revision);
    return json;
}

StepDown::StepDown(const AppPaths &paths, Machines &machines, const CollectorConfig &running,
                   Clock clock, Timing timing, QObject *parent)
    : QObject(parent),
      m_paths(paths),
      m_machines(machines),
      m_clock(std::move(clock)),
      m_timing(timing),
      m_replacedBy(running.replacedBy),
      m_then(running.role == CollectorConfig::Role::Secondary ? Then::Secondary : Then::Off)
{
}

StepDown::State StepDown::steppedDownState() const
{
    return {State::Kind::SteppedDown, successorOf(*m_replacedBy), m_machines.successorsRevision()};
}

StepDown::State StepDown::ask(qint64 machine, std::optional<Time> since)
{
    // The first yes counts: whoever asks later is told whom it was.
    if (m_replacedBy)
        return steppedDownState();
    const auto collector = m_machines.collectorOf(machine);
    if (!collector) {
        // It names it as each stream to this one opens.
        throw RequestError(RequestError::Kind::Conflict,
                           u"this secondary's collector has not named itself yet"_s);
    }
    prune();
    const bool isNew = !m_questions.contains(machine);
    Question &question = m_questions[machine];
    if (question.isRefused && !since) {
        // Told once; asking again is a new question.
        m_questions.remove(machine);
        if (!isNew)
            emit questionsChanged();
        return {State::Kind::Refused, std::nullopt, 0};
    }
    const bool changes = isNew || question.since != since || question.collector != *collector;
    question = {machine, *collector, since, m_clock(), false};
    if (changes)
        emit questionsChanged();
    // One that took this one's place is first; of two, the one by the rule. The others are told
    // its name, and stay as they are.
    if (const Question *first = firstClaim(); first && first->machine != machine)
        return {State::Kind::SteppedDown, first->collector, 0};
    return {State::Kind::Asked, std::nullopt, 0};
}

void StepDown::answer(qint64 machine, bool allow, Then then)
{
    if (m_replacedBy) {
        throw RequestError(
            RequestError::Kind::Conflict,
            u"this collector has stepped down for \"%1\" already"_s.arg(m_replacedBy->name));
    }
    prune();
    const auto asked = m_questions.find(machine);
    if (asked == m_questions.end() || asked->isRefused) {
        throw RequestError(RequestError::Kind::NotFound,
                           u"that machine does not ask this collector to step down"_s);
    }
    const Question *first = firstClaim();
    if (first && first->machine != machine) {
        throw RequestError(
            RequestError::Kind::Conflict,
            u"\"%1\" took the place of this collector first"_s.arg(first->collector.name));
    }
    if (!allow) {
        // A no would leave two roots, as the other one is the primary already.
        if (asked->since) {
            throw RequestError(RequestError::Kind::Conflict,
                               u"\"%1\" took the place of this collector already: make this one "
                               "its secondary, or turn it off"_s.arg(asked->collector.name));
        }
        asked->isRefused = true;
        asked->heard = m_clock();
        emit questionsChanged();
        return;
    }
    if (then == Then::Secondary && !m_machines.hasLocal()) {
        throw RequestError(RequestError::Kind::Conflict,
                           u"this computer's own sessions do not come to this collector, so it "
                           "has no computer that could move: it can only be turned off"_s);
    }
    const Time now = m_clock();
    const CollectorConfig::Replacement by{asked->collector.name, asked->collector.id,
                                          asked->since.value_or(now), now};
    // One last time, so that the new primary asks for the list again (docs/protocol.md,
    // "Stepping down"). First, as it may throw: a revision that grew for nothing harms nobody.
    m_machines.growRevision();
    if (QString error; !CollectorConfig::stepDown(m_paths, by, then == Then::Secondary, error)) {
        qWarning("cannot step down: %s", qPrintable(error));
        throw RequestError(RequestError::Kind::Failed,
                           u"the collector's config.json cannot be written"_s);
    }
    qInfo("stepped down for \"%s\", and is %s from now on", qPrintable(by.name),
          then == Then::Secondary ? "its secondary" : "off");
    m_replacedBy = by;
    m_then = then;
    m_questions.clear();
    emit questionsChanged();
    emit steppedDown();
}

std::optional<Successor> StepDown::takesItsPlace() const
{
    if (m_replacedBy)
        return successorOf(*m_replacedBy);
    if (const Question *first = firstClaim())
        return first->collector;
    return std::nullopt;
}

bool StepDown::hasMovedFor(const Access &access) const
{
    // The owner's token is no machine's, and a secondary's opens what it did, less what it copied.
    if (!m_replacedBy || access.machine == 0 || access.copySettings || access.wasRemoved ||
        access.wasRevoked)
        return false;
    const Time paired = m_machines.pairedAt(access.machine);
    return isSet(paired) && paired <= m_replacedBy->at;
}

QJsonObject StepDown::movedTo() const
{
    return m_replacedBy ? QJsonObject{{"primary"_L1, successorOf(*m_replacedBy).toJson()}}
                        : QJsonObject();
}

void StepDown::mark(QList<Machine> &machines)
{
    prune();
    const Question *first = firstClaim();
    for (Machine &machine : machines) {
        const auto asked = m_questions.constFind(machine.id);
        if (asked == m_questions.cend() || asked->isRefused)
            continue;
        if (first && first->machine != machine.id)
            continue; // it is told the other one's name
        machine.stepDown = asked->since ? u"took_place"_s : u"asked"_s;
        machine.tookPlaceAt = asked->since.value_or(kNoTime);
    }
}

QJsonObject StepDown::status()
{
    prune();
    QJsonObject status;
    if (m_replacedBy) {
        QJsonObject by = successorOf(*m_replacedBy).toJson();
        by.insert("since"_L1, timeToText(m_replacedBy->since));
        status.insert("replaced_by"_L1, by);
        status.insert("then"_L1, m_then == Then::Secondary ? "secondary"_L1 : "off"_L1);
        return status;
    }
    const Question *first = firstClaim();
    QJsonArray questions;
    for (const Question &question : std::as_const(m_questions)) {
        if (question.isRefused || (first && first != &question))
            continue;
        QJsonObject one{{"machine"_L1, question.machine},
                        {"name"_L1, question.collector.name},
                        {"fingerprint"_L1, question.collector.id.toString()}};
        if (question.since)
            one.insert("since"_L1, timeToText(*question.since));
        questions.append(one);
    }
    if (!questions.isEmpty()) {
        status.insert("questions"_L1, questions);
        status.insert("may_be_secondary"_L1, m_machines.hasLocal());
    }
    return status;
}

void StepDown::prune()
{
    const Time now = m_clock();
    bool changed = false;
    for (auto it = m_questions.begin(); it != m_questions.end();) {
        // Of a machine that was removed, or is no secondary any more, or not asked again.
        const bool isGone = !m_machines.collectorOf(it->machine) ||
                            (!it->since && now - it->heard >= m_timing.askLasts);
        if (isGone) {
            it = m_questions.erase(it);
            changed = true;
        } else {
            ++it;
        }
    }
    if (changed)
        emit questionsChanged();
}

const StepDown::Question *StepDown::firstClaim() const
{
    const Question *first = nullptr;
    for (const Question &question : m_questions) {
        if (!question.since)
            continue;
        if (!first || *question.since < *first->since ||
            (*question.since == *first->since &&
             question.collector.id.toString() < first->collector.id.toString()))
            first = &question;
    }
    return first;
}

} // namespace highraven
