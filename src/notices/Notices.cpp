#include "notices/Notices.h"

#include "notices/Log.h"
#include "paired/CollectorWatch.h"
#include "protocol/NoticeMatter.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QSet>

#include <algorithm>
#include <utility>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

// How long what a collector says is held while another one is followed: for as long as it takes to
// see that the other one is gone, or to trust a better one again.
constexpr auto kHold = 2min;
// After a sleep the collector tells of the last hour, and by then most waits are over.
constexpr auto kTooOld = 10min;
// The kind and the name of our own notification, that the main collector is away.
const QString kAway = u"main_away"_s;

} // namespace

Notices::Notices(const AppPaths &paths, CollectorWatch &collectors,
                 std::unique_ptr<Notifier> notifier, const QString &whyNone, Options options,
                 QObject *parent)
    : QObject(parent),
      m_collectors(collectors),
      m_whyNone(whyNone),
      m_options(std::move(options)),
      m_state(paths)
{
    if (notifier) {
        m_presenter = std::make_unique<NoticePresenter>(std::move(notifier));
        connect(m_presenter.get(), &NoticePresenter::clicked, this, &Notices::clicked);
        connect(m_presenter.get(), &NoticePresenter::acted, this, &Notices::acted);
        connect(m_presenter.get(), &NoticePresenter::dismissed, this, &Notices::dismissed);
        connect(m_presenter.get(), &NoticePresenter::shown, this, [this] { m_lastError.clear(); });
        connect(m_presenter.get(), &NoticePresenter::failed, this, [this](const QString &error) {
            m_lastError = error;
            qCWarning(noticesLog).noquote() << "a notification did not show:" << error;
        });
    }
    connect(&collectors, &CollectorWatch::listChanged, this, &Notices::listen);
    connect(&collectors, &CollectorWatch::currentChanged, this, &Notices::follow);
    connect(&collectors, &CollectorWatch::stateChanged, this, &Notices::lookAtOffer);
    connect(&collectors, &CollectorWatch::stateChanged, this, &Notices::lookAtPause);
    m_offer.setSingleShot(true);
    m_offer.setInterval(m_options.tellOfferAfter);
    connect(&m_offer, &QTimer::timeout, this, &Notices::tellOfOffer);
}

Notices::~Notices()
{
    stop();
}

void Notices::start()
{
    m_running = true;
    m_isPaused = m_collectors.isPaused();
    listen();
}

void Notices::stop()
{
    if (!m_running)
        return;
    m_running = false;
    m_offer.stop();
    leave();
}

void Notices::leave()
{
    save();
    m_claims.clear();
    m_sources.clear();
}

void Notices::lookAtPause()
{
    const bool isPaused = m_collectors.isPaused();
    if (std::exchange(m_isPaused, isPaused) == isPaused || !m_running)
        return;
    if (isPaused)
        leave();
    else
        listen();
}

bool Notices::setOn(bool on, QString *error)
{
    if (on == isOn())
        return true;
    m_claims.clear();
    m_sources.clear();
    m_state.setOff(!on);
    const bool saved = m_state.save(error);
    listen();
    return saved;
}

bool Notices::setOnlyInUse(bool only, QString *error)
{
    m_state.setAlways(!only);
    return m_state.save(error);
}

bool Notices::setSounds(const NoticeSounds &sounds, QString *error)
{
    m_state.setSounds(sounds);
    return m_state.save(error);
}

void Notices::showExample(const QString &sound)
{
    if (!m_presenter)
        return;
    // A name of its own for each, as Notifier::show() wants.
    const auto name = [](int number) { return u"example#"_s + QString::number(number); };
    if (m_examples > 0)
        m_presenter->withdraw({name(m_examples)});
    Notice notice;
    notice.kind = u"example"_s;
    notice.title = tr("An example");
    notice.question = tr("This is how a notification looks and sounds.");
    m_presenter->show(notice, {}, name(++m_examples), sound);
}

bool Notices::setMachines(const QStringList &machines, QString *error)
{
    m_state.setMachines(machines);
    return m_state.save(error);
}

void Notices::listen()
{
    if (!m_running || m_isPaused || !m_presenter || !isOn())
        return;
    std::vector<Source> before = std::exchange(m_sources, {});
    QStringList ids;
    for (const auto &link : m_collectors.links()) {
        const Fingerprint id = link->id();
        ids.append(id.toString());
        const auto known = std::ranges::find(before, id, &Source::id);
        if (known != before.end()) {
            m_sources.push_back(std::move(*known));
            m_sources.back().name = link->name();
            continue;
        }
        Source &source = m_sources.emplace_back();
        source.id = id;
        source.name = link->name();
        source.stream = std::make_unique<NoticeStream>(*link, m_options.timing);
        // So that a restart goes on from here.
        connect(source.stream.get(), &NoticeStream::reached, this, &Notices::save);
        connect(source.stream.get(), &NoticeStream::received, this,
                [this, id](const Notice &notice) { take(id, notice); });
        connect(source.stream.get(), &NoticeStream::handled, this,
                [this, id](const QList<qint64> &notices) { takeHandled(id, notices); });
        source.stream->start(m_state.lastId(ids.back()));
    }
    // One that is paired again later starts with what comes then.
    m_state.keepOnly(ids);
    withdrawOfOthers(ids);
    follow();
}

Notices::Source *Notices::find(const Fingerprint &id)
{
    const auto it = std::ranges::find(m_sources, id, &Source::id);
    return it == m_sources.end() ? nullptr : &*it;
}

Notices::Source *Notices::followed()
{
    const CollectorLink *link = m_collectors.current();
    return link ? find(link->id()) : nullptr;
}

// Also what it said before it was known that the last one is gone.
void Notices::follow()
{
    Source *source = followed();
    if (!source)
        return;
    const CollectorRanking::Time now = m_options.clock();
    for (const Source::Held &held : std::exchange(source->held, {})) {
        if (now - held.at <= kHold)
            show(*source, held.notice);
    }
    save();
}

void Notices::take(const Fingerprint &id, const Notice &notice)
{
    Source *source = find(id);
    if (!source)
        return;
    if (source == followed()) {
        show(*source, notice);
    } else {
        const CollectorRanking::Time now = m_options.clock();
        std::erase_if(source->held, [now](const auto &held) { return now - held.at > kHold; });
        source->held.push_back({notice, now});
    }
    save();
}

void Notices::show(const Source &source, const Notice &notice)
{
    if (m_options.now() - notice.time > kTooOld)
        return;
    if (!machines().isEmpty() && !machines().contains(notice.machine, Qt::CaseInsensitive))
        return;
    const QString wait = notice.waitEventId.isEmpty()
                             ? source.id.toString() + u'#' + QString::number(notice.id)
                             : notice.waitEventId;
    CollectorLink *link =
        notice.mustClaim && isOnlyInUse() ? m_collectors.link(source.id) : nullptr;
    if (m_state.wasShown(wait)) {
        // Another computer may hear of it from this collector for the first time.
        if (link)
            NoticeClaim::tellShown(*link, notice);
        return;
    }
    if (std::ranges::any_of(m_claims, [&wait](const auto &claim) { return claim->wait() == wait; }))
        return;
    // With our notifications turned off in the system, another computer has to show it.
    if (link && m_presenter->setting() != Notifier::Setting::Off) {
        claim(*link, notice, wait);
        return;
    }
    m_state.setShown(wait);
    present(source.id.toString(), notice, wait);
}

void Notices::present(const QString &collector, const Notice &notice, const QString &wait)
{
    const ShownNotice shown = ShownNotice::of(notice, collector, wait);
    QList<ShownNotice> showing;
    // A second question means that the first one is over, also when nobody saw the time between.
    QStringList over;
    for (const ShownNotice &one : m_state.showing()) {
        if (one.isAboutSameAs(shown))
            over.append(one.name);
        else
            showing.append(one);
    }
    showing.append(shown);
    m_state.setShowing(showing);
    m_presenter->withdraw(over);
    const bool hasAction = m_action && !notice.sessionId.isEmpty();
    m_presenter->show(notice, hasAction ? m_action(notice.sessionId) : NoticeAction(), wait,
                      sounds().of(notice.kind));
    emit presented();
}

void Notices::settle(const QString &collector, qint64 upToNotice,
                     const std::function<const Session *(const QString &)> &find)
{
    if (!m_presenter)
        return;
    // One from after the newest that the collector has is of a database that it had before. No
    // session will ever be as new as that.
    const auto source = std::ranges::find(m_sources, collector,
                                          [](const Source &one) { return one.id.toString(); });
    const std::optional<qint64> newest =
        source != m_sources.end() ? source->stream->lastId() : std::nullopt;
    const auto isTooNew = [&](const ShownNotice &one) {
        return one.id > upToNotice && (!newest || one.id <= *newest);
    };
    QList<ShownNotice> showing;
    QStringList over;
    for (ShownNotice one : m_state.showing()) {
        if (one.collector == collector && !one.sessionId.isEmpty() && !isTooNew(one)) {
            if (isMatterOver(one.kind, find(one.sessionId), one.wasTrue)) {
                over.append(one.name);
                continue;
            }
        }
        showing.append(one);
    }
    if (showing == m_state.showing())
        return;
    m_state.setShowing(showing);
    m_presenter->withdraw(over);
    save();
}

void Notices::takeHandled(const Fingerprint &id, const QList<qint64> &notices)
{
    if (Source *source = find(id)) {
        std::erase_if(source->held,
                      [&notices](const auto &held) { return notices.contains(held.notice.id); });
    }
    // Not to be shown any more, whatever the verdict is.
    std::erase_if(m_claims, [&](const auto &claim) {
        if (claim->collector() != id || !notices.contains(claim->notice().id))
            return false;
        m_state.setShown(claim->wait());
        return true;
    });
    const QString collector = id.toString();
    QList<ShownNotice> showing;
    QStringList over;
    for (const ShownNotice &one : m_state.showing()) {
        if (one.collector == collector && notices.contains(one.id))
            over.append(one.name);
        else
            showing.append(one);
    }
    m_state.setShowing(showing);
    m_presenter->withdraw(over);
    save();
}

void Notices::opened(const QString &collector, const QString &session)
{
    if (session.isEmpty())
        return;
    QSet<QString> collectors;
    if (!collector.isEmpty())
        collectors.insert(collector);
    QList<ShownNotice> showing;
    QStringList over;
    for (const ShownNotice &one : m_state.showing()) {
        if (one.sessionId == session) {
            over.append(one.name);
            collectors.insert(one.collector);
        } else {
            showing.append(one);
        }
    }
    if (m_presenter && !over.isEmpty()) {
        m_state.setShowing(showing);
        m_presenter->withdraw(over);
        save();
    }
    // Also when none shows here: another device can have one.
    for (const QString &one : std::as_const(collectors))
        tellHandled(one, {{"session"_L1, session}});
}

void Notices::dismissed(const QString &name)
{
    QList<ShownNotice> showing = m_state.showing();
    const auto it = std::ranges::find(showing, name, &ShownNotice::name);
    if (it == showing.end())
        return; // our own, or one that went just now
    const ShownNotice closed = *it;
    showing.erase(it);
    m_state.setShowing(showing);
    save();
    if (closed.id > 0)
        tellHandled(closed.collector, {{"notices"_L1, QJsonArray{closed.id}}});
}

void Notices::tellHandled(const QString &collector, const QJsonObject &what)
{
    for (const auto &link : m_collectors.links()) {
        if (link->id().toString() == collector && link->isAnswering())
            link->client().send("POST", "/notices/handled", what, 5s, 64 * 1024);
    }
}

void Notices::withdrawOfOthers(const QStringList &collectors)
{
    QList<ShownNotice> showing;
    QStringList over;
    for (const ShownNotice &one : m_state.showing()) {
        if (collectors.contains(one.collector))
            showing.append(one);
        else
            over.append(one.name);
    }
    m_state.setShowing(showing);
    m_presenter->withdraw(over);
}

void Notices::claim(CollectorLink &link, const Notice &notice, const QString &wait)
{
    const auto &claim =
        m_claims.emplace_back(std::make_unique<NoticeClaim>(link, notice, wait, m_options.idle));
    connect(claim.get(), &NoticeClaim::decided, this,
            [this, claim = claim.get()](bool show) { decided(claim, show); });
    claim->start(m_options.claimLimit);
}

void Notices::decided(const NoticeClaim *claim, bool show)
{
    const auto it =
        std::ranges::find_if(m_claims, [claim](const auto &one) { return one.get() == claim; });
    if (it == m_claims.end())
        return;
    NoticeClaim *done = it->release(); // it is telling us this, so it goes later
    m_claims.erase(it);
    done->deleteLater();
    // Also when another computer shows it, so that it does not show here after a move.
    m_state.setShown(done->wait());
    if (show)
        present(done->collector().toString(), done->notice(), done->wait());
    save();
}

void Notices::save()
{
    for (const Source &source : m_sources) {
        auto id = source.stream->lastId();
        if (!id)
            continue;
        // After a restart the collector tells again of what is not decided yet.
        for (const auto &claim : m_claims) {
            if (claim->collector() == source.id)
                id = std::min(*id, claim->notice().id - 1);
        }
        m_state.setLastId(source.id.toString(), *id);
    }
    if (QString error; !m_state.save(&error))
        qCWarning(noticesLog).noquote() << "cannot remember the notices:" << error;
}

void Notices::lookAtOffer()
{
    if (const CollectorLink *main = m_collectors.main(); !main || main->isAnswering())
        m_hasToldOffer = false;
    if (!m_collectors.offered()) {
        m_offer.stop();
        takeBackOffer();
    } else if (m_running && !m_hasToldOffer && !m_offer.isActive()) {
        m_offer.start();
    }
}

void Notices::tellOfOffer()
{
    const CollectorLink *offered = m_collectors.offered();
    if (!offered || !m_presenter || !isOn())
        return;
    m_hasToldOffer = true;
    Notice notice;
    notice.kind = kAway;
    notice.title = m_collectors.main()->name();
    notice.question = tr("Notifications wait for it. To use \"%1\" meanwhile, open High Raven.")
                          .arg(offered->name());
    m_isTellingOffer = true;
    m_presenter->show(notice, {}, kAway, sounds().of(kAway));
}

// The main one is back, or the user has agreed to the other one.
void Notices::takeBackOffer()
{
    if (std::exchange(m_isTellingOffer, false))
        m_presenter->withdraw({kAway});
}

QString Notices::from() const
{
    const CollectorLink *current = m_collectors.current();
    const auto source =
        current ? std::ranges::find(m_sources, current->id(), &Source::id) : m_sources.end();
    return source != m_sources.end() && source->stream->isReached() ? source->name : QString();
}

Notifier::Setting Notices::system() const
{
    if (!m_presenter)
        return Notifier::Setting::Unknown;
    m_presenter->look(); // for the next time
    return m_presenter->setting();
}

} // namespace highraven
