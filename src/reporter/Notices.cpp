#include "reporter/Notices.h"

#include "paired/CollectorWatch.h"
#include "reporter/Log.h"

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

QString toText(Notifier::Setting setting)
{
    switch (setting) {
    case Notifier::Setting::On:
        return u"on"_s;
    case Notifier::Setting::Off:
        return u"off"_s;
    case Notifier::Setting::Unknown:
        break;
    }
    return u"unknown"_s;
}

} // namespace

Notices::Notices(const AppPaths &paths, const ReporterConfig::Notifications &config,
                 CollectorWatch &collectors, std::unique_ptr<Notifier> notifier,
                 const QString &whyNone, Options options, QObject *parent)
    : QObject(parent),
      m_config(config),
      m_collectors(collectors),
      m_whyNone(whyNone),
      m_options(std::move(options)),
      m_state(paths)
{
    if (notifier) {
        m_presenter = std::make_unique<NoticePresenter>(std::move(notifier));
        connect(m_presenter.get(), &NoticePresenter::clicked, this, &Notices::clicked);
        connect(m_presenter.get(), &NoticePresenter::shown, this, [this] {
            m_lastShown = QDateTime::currentDateTimeUtc();
            m_lastError.clear();
        });
        connect(m_presenter.get(), &NoticePresenter::failed, this, [this](const QString &error) {
            m_lastError = error;
            qCWarning(reporterLog).noquote() << "a notification did not show:" << error;
        });
    }
    connect(&collectors, &CollectorWatch::listChanged, this, &Notices::listen);
    connect(&collectors, &CollectorWatch::currentChanged, this, &Notices::follow);
    connect(&collectors, &CollectorWatch::stateChanged, this, &Notices::lookAtOffer);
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
    listen();
}

void Notices::stop()
{
    if (!m_running)
        return;
    m_running = false;
    m_offer.stop();
    save();
    m_claims.clear();
    m_sources.clear();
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

void Notices::listen()
{
    if (!m_running || !m_presenter || !isOn())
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
        source.stream->start(m_state.lastId(ids.back()));
    }
    // One that is paired again later starts with what comes then.
    m_state.keepOnly(ids);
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
    if (const auto &machines = m_config.machines;
        !machines.isEmpty() && !machines.contains(notice.machine, Qt::CaseInsensitive))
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
    m_presenter->show(notice);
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
        m_presenter->show(done->notice());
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
        qCWarning(reporterLog).noquote() << "cannot remember the notices:" << error;
}

void Notices::lookAtOffer()
{
    if (const CollectorLink *main = m_collectors.main(); !main || main->isAnswering())
        m_hasToldOffer = false;
    if (!m_collectors.offered())
        m_offer.stop();
    else if (m_running && !m_hasToldOffer && !m_offer.isActive())
        m_offer.start();
}

void Notices::tellOfOffer()
{
    const CollectorLink *offered = m_collectors.offered();
    if (!offered || !m_presenter || !isOn())
        return;
    m_hasToldOffer = true;
    Notice notice;
    notice.kind = u"main_away"_s;
    notice.title = m_collectors.main()->name();
    notice.question = tr("Notifications wait for it. To use \"%1\" meanwhile, open High Raven.")
                          .arg(offered->name());
    m_presenter->show(notice);
}

QJsonObject Notices::status() const
{
    const CollectorLink *current = m_collectors.current();
    const auto source =
        current ? std::ranges::find(m_sources, current->id(), &Source::id) : m_sources.end();
    const bool isReached = source != m_sources.end() && source->stream->isReached();
    if (m_presenter)
        m_presenter->look(); // for the next time
    return {
        {"on"_L1, isOn()},
        {"only_in_use"_L1, isOnlyInUse()},
        {"why_none"_L1, m_whyNone},
        {"from"_L1, isReached ? source->name : QString()},
        {"system"_L1, toText(m_presenter ? m_presenter->setting() : Notifier::Setting::Unknown)},
        {"last_shown"_L1, m_lastShown.isValid() ? m_lastShown.toString(Qt::ISODate) : QString()},
        {"last_error"_L1, m_lastError}};
}

} // namespace highraven
