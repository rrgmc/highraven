#include "ui/data/PairedChoice.h"

#include <utility>

namespace highraven
{

namespace
{

CollectorEntry entryOf(const CollectorLink &link, bool isMain)
{
    QString problem;
    switch (link.state()) {
    case CollectorLink::State::Answering:
        break;
    case CollectorLink::State::Looking:
        problem = PairedChoice::tr("no answer yet");
        break;
    case CollectorLink::State::Silent:
        problem = PairedChoice::tr("does not answer");
        break;
    case CollectorLink::State::Removed:
        problem = PairedChoice::tr("has removed this computer");
        break;
    case CollectorLink::State::Refused:
        problem = PairedChoice::tr("does not know this computer");
        break;
    }
    return {link.id().toString(), link.name(), link.place() ? link.place()->toString() : QString(),
            link.isAnswering(),   problem,     isMain};
}

} // namespace

PairedChoice::PairedChoice(const AppPaths &paths, const CollectorLink::Timing &timing,
                           CollectorWatch::Clock clock, QObject *parent)
    : CollectorChoice(parent), m_watch(paths, TokenKind::Ui, timing, std::move(clock))
{
    connect(&m_watch, &CollectorWatch::listChanged, this, &CollectorChoice::changed);
    connect(&m_watch, &CollectorWatch::currentChanged, this, [this] {
        m_wasAnswering = m_watch.current() && m_watch.current()->isAnswering();
        emit changed();
        emit currentChanged();
    });
    connect(&m_watch, &CollectorWatch::stateChanged, this, [this] {
        emit changed();
        const bool isAnswering = m_watch.current() && m_watch.current()->isAnswering();
        if (isAnswering && !std::exchange(m_wasAnswering, isAnswering))
            emit currentAnswers();
        m_wasAnswering = isAnswering;
    });
    m_watch.start(); // what is wrong with the list is in problem()
}

QList<CollectorEntry> PairedChoice::collectors() const
{
    QList<CollectorEntry> all;
    for (const auto &link : m_watch.links())
        all.append(entryOf(*link, link.get() == m_watch.main()));
    return all;
}

std::optional<CollectorEntry> PairedChoice::current() const
{
    const CollectorLink *link = m_watch.current();
    return link ? std::optional(entryOf(*link, link == m_watch.main())) : std::nullopt;
}

std::optional<CollectorEntry> PairedChoice::offered() const
{
    const CollectorLink *link = m_watch.offered();
    return link ? std::optional(entryOf(*link, false)) : std::nullopt;
}

QString PairedChoice::useInstead(const QString &id)
{
    const auto fingerprint = Fingerprint::fromString(id);
    QString error;
    if (fingerprint && m_watch.useInstead(*fingerprint, &error))
        m_watch.chooseAutomatically();
    return error;
}

QString PairedChoice::useMain()
{
    QString error;
    m_watch.useMain(&error);
    m_watch.chooseAutomatically();
    return error;
}

void PairedChoice::choose(const QString &id)
{
    if (const auto fingerprint = Fingerprint::fromString(id))
        m_watch.choose(*fingerprint);
}

QString PairedChoice::problem() const
{
    if (!m_watch.error().isEmpty())
        return tr("The list of collectors cannot be read: %1").arg(m_watch.error());
    if (m_watch.links().empty())
        return tr("This computer is not paired with a collector yet.");
    return {};
}

PinnedClient *PairedChoice::client(const QString &id)
{
    const auto fingerprint = Fingerprint::fromString(id);
    CollectorLink *link = fingerprint ? m_watch.link(*fingerprint) : nullptr;
    return link ? &link->client() : nullptr;
}

QString PairedChoice::machine() const
{
    return machineName(m_watch.paths());
}

void PairedChoice::failed()
{
    if (CollectorLink *link = m_watch.current())
        link->lookNow();
}

} // namespace highraven
