#include "reporter/Reporter.h"

#include "paired/CollectorWatch.h"
#include "platform/channel/AutostartCommand.h"
#include "platform/channel/ProgramChannel.h"
#include "platform/core/LogFile.h"
#include "platform/core/ProcessWatch.h"
#include "platform/core/Programs.h"
#include "platform/core/SystemChanges.h"
#include "reporter/AccountIds.h"
#include "reporter/BrokenTurns.h"
#include "reporter/Liveness.h"
#include "reporter/Log.h"
#include "reporter/Notices.h"
#include "reporter/Outbox.h"
#include "reporter/ReporterStart.h"
#include "reporter/SessionCache.h"
#include "reporter/SessionQueues.h"
#include "reporter/Summaries.h"
#include "reporter/TrackingPause.h"

#include <highraven/Version.h>

#include <QCoreApplication>
#include <QEventLoop>
#include <QJsonArray>
#include <QTimer>

#include <utility>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

// For the events in hand when it stops. Windows ends a program 5 s after it said that the user
// signs out, and what is not done goes to the spool, so nothing is lost with less.
constexpr auto kStopTime = 3s;

QString toText(const QDateTime &time)
{
    return time.isValid() ? time.toUTC().toString(Qt::ISODate) : QString();
}

} // namespace

Reporter::Options Reporter::systemOptions(const AppPaths &paths, bool tray)
{
    Options options;
    options.tray = tray;
    options.notifier = systemNotifier(paths, tray, &options.whyNoNotifier);
    options.autostart = systemAutostart(paths, App::Reporter);
    return options;
}

Reporter::Reporter(const AppPaths &paths, Options options, QObject *parent)
    : QObject(parent), m_paths(paths), m_options(std::move(options)), m_lock(paths, App::Reporter)
{
}

Reporter::~Reporter()
{
    stop();
}

InstanceLock::Result Reporter::start()
{
    const InstanceLock::Result result = m_lock.take();
    m_error = m_lock.errorString();
    if (result != InstanceLock::Result::Taken)
        return result;
    logToFile(m_paths.dataFolder(App::Reporter) + u"/reporter.log"_s);
    if (startWork())
        return result;
    qCWarning(reporterLog).noquote() << "cannot start:" << m_error;
    m_channel.reset();
    m_notices.reset();
    m_liveness.reset();
    m_brokenTurns.reset();
    m_intake.reset();
    m_queues.reset();
    m_accounts.reset();
    m_outbox.reset();
    m_collectors.reset();
    m_ecAppLog.reset();
    m_lock.release();
    return InstanceLock::Result::Failed;
}

bool Reporter::startWork()
{
    const QDateTime now = QDateTime::currentDateTimeUtc();
    const auto config = ReporterConfig::load(m_paths, m_error);
    if (!config)
        return false;
    m_config = *config;
    m_ecAppLog.start(m_config.ecapplog, u"highraven-reporter"_s, u"reporter"_s);
    m_cache = std::make_unique<SessionCache>(m_paths);
    if (!m_cache->load(now, &m_error))
        return false;
    // With a list that cannot be read there is nowhere to send events to, or to keep them for. They
    // stay in the spool until it is mended.
    m_collectors = std::make_unique<CollectorWatch>(m_paths, TokenKind::Reporter);
    if (!m_collectors->start(&m_error))
        return false;
    m_outbox = std::make_unique<Outbox>(m_paths, *m_collectors, CollectorSender::Options());
    if (!m_outbox->start(&m_error))
        return false;
    m_summaries =
        std::make_unique<Summaries>(m_paths, m_config, *m_cache, *m_outbox, Summaries::Options());
    AccountIds::Options accounts;
    // A test copy does not run the user's own, unless its config names one.
    accounts.mayLookForClaude = maySetUpSystem(m_paths);
    m_accounts = std::make_unique<AccountIds>(m_paths, m_config, accounts);
    m_accounts->start();
    m_queues =
        std::make_unique<SessionQueues>(m_paths, m_config, *m_cache, *m_outbox, m_summaries.get(),
                                        m_accounts.get(), SessionQueues::Options());
    m_ui = std::make_unique<UiOpener>(m_paths, m_options.startUi);
    connect(m_ui.get(), &UiOpener::failed, this, [](const QString &why) {
        qCWarning(reporterLog).noquote() << "cannot open the UI:" << why;
    });
    m_notices = std::make_unique<Notices>(m_paths, m_config.notifications, *m_collectors,
                                          std::move(m_options.notifier), m_options.whyNoNotifier,
                                          Notices::Options());
    connect(m_notices.get(), &Notices::clicked, this, &Reporter::openUi);
    m_channel = std::make_unique<ProgramChannel>(
        m_paths, App::Reporter,
        [this](const QJsonObject &request, const ProgramChannel::Answer &done) {
            answer(request, done);
        });
    if (!m_channel->listen(&m_error))
        return false;
    // Last: from here on events come.
    m_intake = std::make_unique<Intake>(m_paths, *m_queues,
                                        Intake::Options{.port = m_paths.ports().reporter});
    m_queues->setHandled([this](const QString &id) { m_intake->handled(id); });
    if (!m_intake->start(&m_error))
        return false;
    m_liveness = std::make_unique<Liveness>(
        *m_cache, *m_queues, systemProcessWatch(),
        [this](std::function<void()> then) { m_intake->afterEvents(std::move(then)); },
        Liveness::Options());
    m_liveness->start();
    m_brokenTurns = std::make_unique<BrokenTurns>(*m_cache, *m_queues, BrokenTurns::Options());
    m_brokenTurns->start();
    m_since = now;
    m_running = true;
    noteWhatToStart();
    m_notices->start();
    qCInfo(reporterLog).noquote() << "started, version" << kVersion << "on port" << m_intake->port()
                                  << "with" << m_collectors->links().size() << "collectors";
    return true;
}

void Reporter::stop()
{
    if (!m_running)
        return;
    m_running = false;
    m_notices->stop();
    m_liveness.reset(); // what ends from here on is noticed at the next start
    m_brokenTurns.reset();
    m_intake->stopTaking(m_onPurpose ? Intake::Stop::OnPurpose : Intake::Stop::Ending);
    // What the intake gave before that is still on its way here.
    QCoreApplication::sendPostedEvents(m_intake.get());
    if (!m_queues->isIdle()) {
        QEventLoop loop;
        connect(m_queues.get(), &SessionQueues::becameIdle, &loop, &QEventLoop::quit);
        QTimer::singleShot(kStopTime, &loop, &QEventLoop::quit);
        loop.exec();
    }
    const int left = m_queues->count();
    m_intake->stop(); // spools them
    m_channel->close();
    m_summaries->cancel();
    m_outbox->stop();
    qCInfo(reporterLog) << "stopped," << left << "events back in the spool";
    m_ecAppLog.reset();
}

void Reporter::quitOnPurpose()
{
    leave(true);
}

void Reporter::leave(bool onPurpose)
{
    m_onPurpose = onPurpose;
    m_leaving = true;
    QCoreApplication::quit();
}

// The entry can have been changed in the system's settings since the last time.
void Reporter::noteWhatToStart()
{
    if (!m_options.autostart)
        return;
    const bool on = m_options.autostart->state() == Autostart::State::On;
    if (QString error;
        !setReporterToStart(m_paths, on ? trayProgram(App::Reporter) : QString(), &error))
        qCWarning(reporterLog).noquote() << "cannot tell the hooks what to start:" << error;
}

bool Reporter::setAutostart(bool on, QString *error)
{
    if (!m_options.autostart || !m_options.autostart->setOn(on, error))
        return false;
    noteWhatToStart();
    return true;
}

bool Reporter::changeConfig(const ReporterConfig &before, const ReporterConfig &after,
                            QString *error)
{
    QString why;
    const bool isWritten = ReporterConfig::change(m_paths, before, after, why);
    const auto config = isWritten ? ReporterConfig::load(m_paths, why) : std::nullopt;
    if (!config) {
        if (error)
            *error = why;
        return false;
    }
    // The queues and the summaries look at it whenever they need it.
    m_config = *config;
    if (m_queues)
        m_queues->followConfig();
    if (m_notices)
        m_notices->setConfig(m_config.notifications);
    return true;
}

void Reporter::openUi(const QString &sessionId)
{
    if (m_ui)
        m_ui->open(sessionId);
}

void Reporter::answer(const QJsonObject &request,
                      const std::function<void(const QJsonObject &)> &done)
{
    const QString action = request.value("do"_L1).toString();
    if (action == "status"_L1) {
        done(status());
    } else if (action == "stop"_L1) {
        done({{"ok"_L1, true}});
        // Once the answer is on its way.
        QTimer::singleShot(50ms, this, &Reporter::quitOnPurpose);
    } else if (action == "giveWay"_L1) {
        // To the version with an icon, which waits for the lock. It can ask more than once.
        done({{"ok"_L1, true}});
        if (!std::exchange(m_leaving, true))
            QTimer::singleShot(50ms, this, [this] { leave(false); });
    } else if (action == "autostart"_L1) {
        done(answerAutostart(request, m_options.autostart.get()));
        noteWhatToStart();
    } else if (action == "summarize"_L1) {
        m_summaries->write(
            request.value("session"_L1).toString(), request.value("dry_run"_L1).toBool(),
            [done](const QString &summary, const QString &error) {
                done(error.isEmpty() ? QJsonObject{{"ok"_L1, true}, {"summary"_L1, summary}}
                                     : QJsonObject{{"ok"_L1, false}, {"error"_L1, error}});
            });
    } else {
        done({{"ok"_L1, false}, {"error"_L1, u"unknown"_s}});
    }
}

QJsonObject Reporter::status() const
{
    QJsonArray collectors;
    for (const auto &sender : m_outbox->senders()) {
        const SendQueue &queue = sender->queue();
        const CollectorLink &link = sender->link();
        collectors.append(QJsonObject{{"name"_L1, link.name()},
                                      {"fingerprint"_L1, link.id().toString()},
                                      {"address"_L1, link.place().value_or(HostPort()).toString()},
                                      {"followed"_L1, &link == m_collectors->current()},
                                      {"reached"_L1, link.isAnswering()},
                                      {"queued"_L1, queue.count()},
                                      {"queued_bytes"_L1, queue.bytes()},
                                      {"dropped"_L1, queue.dropped()},
                                      {"refused"_L1, sender->refused()},
                                      {"last_sent"_L1, toText(sender->lastSent())},
                                      {"last_error"_L1, sender->lastError()}});
    }
    const CollectorLink *offered = m_collectors->offered();
    return {{"ok"_L1, true},
            {"tray"_L1, m_options.tray},
            {"version"_L1, QLatin1StringView(kVersion)},
            {"pid"_L1, QCoreApplication::applicationPid()},
            {"since"_L1, toText(m_since)},
            {"machine"_L1, m_config.machine},
            {"port"_L1, m_intake->port()},
            {"sessions"_L1, m_cache->keys().size()},
            {"in_hand"_L1, m_queues->count()},
            {"paused"_L1, isTrackingPaused(m_paths)},
            {"collectors"_L1, collectors},
            {"offered"_L1, offered ? offered->name() : QString()},
            {"unreadable"_L1, m_queues->formats().toJson()},
            {"notifications"_L1, m_notices->status()},
            {"summaries"_L1, QJsonObject{{"automatic"_L1, m_config.summaries.automatic},
                                         {"running"_L1, m_summaries->running()},
                                         {"waiting"_L1, m_summaries->waiting()},
                                         {"last_sent"_L1, toText(m_summaries->lastSent())},
                                         {"last_error"_L1, m_summaries->lastError()}}}};
}

} // namespace highraven
