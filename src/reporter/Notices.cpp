#include "reporter/Notices.h"

#include "reporter/Log.h"

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

// How long what a collector says is held while another one is followed: for as long as it takes to
// see that the other one is gone, or to trust a better one again.
constexpr auto kHold = 2min;
constexpr auto kLookEvery = 1s;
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

Notices::Notices(const AppPaths &paths, const ReporterConfig &config,
                 std::unique_ptr<Notifier> notifier, const QString &whyNone, Options options,
                 QObject *parent)
    : QObject(parent),
      m_config(config),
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
    m_look.setInterval(kLookEvery);
    connect(&m_look, &QTimer::timeout, this, &Notices::update);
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
    m_look.stop();
    save();
    m_sources.clear();
}

bool Notices::setOn(bool on, QString *error)
{
    if (on == isOn())
        return true;
    m_look.stop();
    m_sources.clear();
    m_state.setOff(!on);
    const bool saved = m_state.save(error);
    if (m_running)
        listen();
    return saved;
}

void Notices::listen()
{
    if (!m_presenter || !isOn())
        return;
    m_followed =
        std::make_unique<FollowedCollector>(int(m_config.collectors.size()), m_options.clock());
    for (const ReporterConfig::Collector &collector : m_config.collectors) {
        const int index = int(m_sources.size());
        Source &source = m_sources.emplace_back();
        source.stream = std::make_unique<NoticeStream>(collector, m_options.timing);
        connect(source.stream.get(), &NoticeStream::reached, this, [this, index] {
            m_followed->reached(index, m_options.clock());
            save(); // so that a restart goes on from here
            update();
        });
        connect(source.stream.get(), &NoticeStream::lost, this, [this, index] {
            m_followed->lost(index, m_options.clock());
            update();
        });
        connect(source.stream.get(), &NoticeStream::received, this,
                [this, index](const Notice &notice) { take(index, notice); });
        source.stream->start(m_state.lastId(collector.name));
    }
}

void Notices::update()
{
    if (m_sources.empty())
        return;
    const FollowedCollector::Time now = m_options.clock();
    const int before = m_followed->current();
    const int current = m_followed->update(now);
    if (current >= 0 && current != before) {
        Source &source = m_sources.at(std::size_t(current));
        qCInfo(reporterLog).noquote() << "notices now come from collector" << source.stream->name();
        for (const Source::Held &held : std::exchange(source.held, {})) {
            if (now - held.at <= kHold)
                show(source, held.notice);
        }
        save();
    }
    if (m_followed->isSettled())
        m_look.stop();
    else if (!m_look.isActive())
        m_look.start();
}

void Notices::take(int index, const Notice &notice)
{
    Source &source = m_sources.at(std::size_t(index));
    const FollowedCollector::Time now = m_options.clock();
    update();
    if (index == m_followed->current()) {
        show(source, notice);
    } else {
        std::erase_if(source.held, [now](const auto &held) { return now - held.at > kHold; });
        source.held.push_back({notice, now});
    }
    save();
}

void Notices::show(const Source &source, const Notice &notice)
{
    if (m_options.now() - notice.time > kTooOld)
        return;
    if (const auto &machines = m_config.notifications.machines;
        !machines.isEmpty() && !machines.contains(notice.machine, Qt::CaseInsensitive))
        return;
    const QString wait = notice.waitEventId.isEmpty()
                             ? source.stream->name() + u'#' + QString::number(notice.id)
                             : notice.waitEventId;
    if (m_state.isNew(wait))
        m_presenter->show(notice);
}

void Notices::save()
{
    for (const Source &source : m_sources) {
        if (const auto id = source.stream->lastId())
            m_state.setLastId(source.stream->name(), *id);
    }
    if (QString error; !m_state.save(&error))
        qCWarning(reporterLog).noquote() << "cannot remember the notices:" << error;
}

QJsonObject Notices::status() const
{
    const int current = m_sources.empty() ? -1 : m_followed->current();
    if (m_presenter)
        m_presenter->look(); // for the next time
    return {
        {"on"_L1, isOn()},
        {"why_none"_L1, m_whyNone},
        {"from"_L1, current < 0 ? QString() : m_sources.at(std::size_t(current)).stream->name()},
        {"system"_L1, toText(m_presenter ? m_presenter->setting() : Notifier::Setting::Unknown)},
        {"last_shown"_L1, m_lastShown.isValid() ? m_lastShown.toString(Qt::ISODate) : QString()},
        {"last_error"_L1, m_lastError}};
}

} // namespace highraven
