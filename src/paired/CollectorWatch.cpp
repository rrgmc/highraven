#include "paired/CollectorWatch.h"

#include "paired/OwnPairer.h"
#include "protocol/ProtocolVersion.h"

#include <QFileInfo>
#include <QLoggingCategory>

#include <algorithm>
#include <utility>

namespace highraven
{

using namespace std::chrono_literals;

CollectorWatch::CollectorWatch(const AppPaths &paths, TokenKind kind,
                               const CollectorLink::Timing &timing, Clock clock, QObject *parent)
    : QObject(parent),
      m_paths(paths),
      m_kind(kind),
      m_timing(timing),
      m_clock(std::move(clock)),
      m_list(paths),
      m_search(paths),
      m_ownPairer(std::make_unique<OwnPairer>(paths))
{
    m_search.setWait(timing.searchFor);
    m_search.setPauses(timing.firstSearchPause, timing.lastSearchPause);
    m_decide.setSingleShot(true);
    connect(&m_decide, &QTimer::timeout, this, &CollectorWatch::decide);
    connect(&m_files, &QFileSystemWatcher::directoryChanged, this,
            &CollectorWatch::readWhenChanged);
    m_look.setInterval(timing.lookAtFiles);
    connect(&m_look, &QTimer::timeout, this, [this] {
        readWhenChanged();
        m_ownPairer->look();
    });
    connect(m_ownPairer.get(), &OwnPairer::paired, this, &CollectorWatch::readWhenChanged);
}

CollectorWatch::~CollectorWatch() = default;

bool CollectorWatch::start(QString *error)
{
    m_started = true;
    readList();
    // The folder, as the file is replaced whole. It may not be there yet.
    m_files.addPath(QFileInfo(m_list.path()).absolutePath());
    m_look.start();
    m_ownPairer->look();
    if (error)
        *error = m_error;
    return m_error.isEmpty();
}

CollectorLink *CollectorWatch::link(const Fingerprint &id) const
{
    const auto it =
        std::ranges::find_if(m_links, [&id](const auto &one) { return one->id() == id; });
    return it == m_links.end() ? nullptr : it->get();
}

void CollectorWatch::choose(const Fingerprint &id)
{
    m_ranking.choose(id);
    decide();
    emit stateChanged();
}

void CollectorWatch::chooseAutomatically()
{
    m_ranking.chooseAutomatically(m_clock());
    decide();
    emit stateChanged();
}

bool CollectorWatch::useInstead(const Fingerprint &id, QString *error)
{
    return change([&id](PairedList::Content &content) { content.useInstead(id); }, error);
}

bool CollectorWatch::useMain(QString *error)
{
    return change([](PairedList::Content &content) { content.standIn.reset(); }, error);
}

void CollectorWatch::lookNow()
{
    readWhenChanged();
    m_ownPairer->look();
    for (const auto &link : m_links)
        link->lookNow();
}

void CollectorWatch::setPaused(bool paused)
{
    if (std::exchange(m_isPaused, paused) == paused)
        return;
    // Else an answer from before would count as one that has lasted the whole pause.
    m_ranking.forgetAnswers(m_clock());
    for (const auto &link : m_links)
        link->setPaused(paused);
    decide();
    emit stateChanged();
}

bool CollectorWatch::change(const std::function<void(PairedList::Content &)> &change,
                            QString *error)
{
    const bool done = m_list.change(change, error);
    readWhenChanged();
    return done;
}

bool CollectorWatch::forget(const Fingerprint &id, QString *error)
{
    const CollectorLink *known = link(id);
    if (!known)
        return true;
    // With the UI's token, whichever program this is: only that one may remove a machine. The
    // collector may be off. Then its list keeps this computer until somebody removes it there.
    if (const auto place = known->place()) {
        auto *client = new PinnedClient(id, this);
        client->setHeader(kProtocolHeader, QByteArray::number(protocolVersion()));
        client->setToken(known->collector().uiToken);
        client->setAddress(place->host, place->port);
        connect(client->send("DELETE", "/machines/this", {}, 5s), &PinnedReply::finished, this,
                [this, client, name = known->name()](const PinnedAnswer &answer) {
                    client->deleteLater();
                    // 401: it had removed this computer before.
                    emit forgotten(name, answer.status == 204 || answer.status == 401);
                });
    } else {
        QMetaObject::invokeMethod(
            this, [this, name = known->name()] { emit forgotten(name, false); },
            Qt::QueuedConnection);
    }
    return change([&id](PairedList::Content &content) { content.remove(id); }, error);
}

void CollectorWatch::readWhenChanged()
{
    if (!m_started)
        return;
    const QFileInfo file(m_list.path());
    if (std::pair(file.lastModified(), file.size()) != m_seen)
        readList();
    if (m_files.directories().isEmpty())
        m_files.addPath(file.absolutePath());
}

void CollectorWatch::readList()
{
    const QFileInfo file(m_list.path());
    m_seen = {file.lastModified(), file.size()};
    QString error;
    const auto content = m_list.load(&error);
    if (error != m_error) {
        m_error = error;
        if (!error.isEmpty())
            qWarning("the paired collectors: %s", qPrintable(error));
        emit stateChanged();
    }
    // Without one it goes on with what it knew, and reads again at the next look: another program
    // may only have had the file open.
    if (content)
        apply(*content);
    else
        m_seen = {};
}

void CollectorWatch::apply(const PairedList::Content &content)
{
    QList<std::pair<Fingerprint, QString>> before;
    for (const auto &link : m_links)
        before.append({link->id(), link->name()});
    // First, as the Outbox looks at them when the list changes: what waited for one that this
    // computer moved away from goes to the one it moved to.
    const bool movesChanged = m_moved != content.moved || m_moving != content.moving;
    m_moved = content.moved;
    m_moving = content.moving;

    std::vector<std::unique_ptr<CollectorLink>> links;
    bool hasNewToken = false;
    QList<Fingerprint> order;
    for (const KnownCollector &collector : content.collectors) {
        order.append(collector.id);
        const auto known = std::ranges::find_if(
            m_links, [&](const auto &one) { return one && one->id() == collector.id; });
        if (known != m_links.end()) {
            if (collector.id == m_current &&
                (*known)->collector().token(m_kind) != collector.token(m_kind))
                hasNewToken = true;
            (*known)->update(collector);
            links.push_back(std::move(*known));
            continue;
        }
        auto link = std::make_unique<CollectorLink>(collector, m_kind, m_search, m_timing);
        connect(link.get(), &CollectorLink::stateChanged, this,
                [this, link = link.get()] { note(*link); });
        connect(link.get(), &CollectorLink::learned, this, [this](const KnownCollector &news) {
            QString error;
            const bool done = change(
                [&news](PairedList::Content &all) {
                    if (KnownCollector *one = all.find(news.id)) {
                        one->name = news.name;
                        one->last = news.last;
                    }
                },
                &error);
            if (!done)
                qWarning("cannot note where a collector is: %s", qPrintable(error));
        });
        connect(link.get(), &CollectorLink::learnedSuccessors, this,
                [this](const Fingerprint &id, const Successors &successors) {
                    keepSuccessors(id, successors);
                });
        link->setPaused(m_isPaused);
        link->start();
        links.push_back(std::move(link));
    }
    // Those that are left were taken off the list. One of them may be the one that is speaking.
    std::vector<std::unique_ptr<CollectorLink>> gone = std::exchange(m_links, std::move(links));
    m_ranking.setOrder(order, m_clock());
    m_ranking.setStandIn(content.standIn ? std::optional(content.standIn->id) : std::nullopt,
                         m_clock());

    QList<std::pair<Fingerprint, QString>> after;
    for (const auto &link : m_links)
        after.append({link->id(), link->name()});
    if (after != before)
        emit listChanged();
    for (auto &link : gone) {
        if (link) {
            link->disconnect(this);
            link.release()->deleteLater();
        }
    }
    decide();
    if (hasNewToken)
        emit currentChanged();
    if (movesChanged)
        emit this->movesChanged();
}

void CollectorWatch::keepSuccessors(const Fingerprint &id, const Successors &successors)
{
    QString error;
    const bool done = change(
        [&id, &successors](PairedList::Content &all) {
            // Only a greater revision, of the same collector: an answer that was delayed never
            // puts back a secondary that was taken back since (docs/protocol.md, "Moving to a new
            // primary").
            KnownCollector *one = all.find(id);
            if (one && successors.revision > one->successors.revision)
                one->successors = successors;
        },
        &error);
    if (!done)
        qWarning("cannot keep the secondaries of a collector: %s", qPrintable(error));
}

void CollectorWatch::note(const CollectorLink &link)
{
    const CollectorRanking::Time now = m_clock();
    if (link.isAnswering())
        m_ranking.noteAnswer(link.id(), now);
    else if (link.state() != CollectorLink::State::Looking)
        m_ranking.noteSilence(link.id(), now);
    emit stateChanged();
    decide();
}

void CollectorWatch::decide()
{
    const CollectorRanking::Time now = m_clock();
    const Fingerprint current = m_ranking.current(now);
    if (const auto next = m_ranking.nextLook(now)) {
        m_decide.start(std::max(std::chrono::ceil<std::chrono::milliseconds>(*next - now), 1ms));
    } else {
        m_decide.stop();
    }
    const auto offered = m_ranking.offered(now);
    const bool isNewOffer = std::exchange(m_offered, offered) != offered;
    const bool hasMoved = std::exchange(m_current, current) != current;
    if (hasMoved)
        emit currentChanged();
    if (isNewOffer)
        emit stateChanged();
    // The main one is back, so the yes has done its work. Later, as this can be in the middle of
    // reading the list.
    if (m_ranking.isStandInOver(now))
        QMetaObject::invokeMethod(this, &CollectorWatch::endStandIn, Qt::QueuedConnection);
}

void CollectorWatch::endStandIn()
{
    // It may have gone again meanwhile.
    if (!m_ranking.isStandInOver(m_clock()))
        return;
    if (QString error; !useMain(&error))
        qWarning("cannot note that the main collector is back: %s", qPrintable(error));
}

} // namespace highraven
