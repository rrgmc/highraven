#include "watcher/Watcher.h"

#include "paired/CollectorMover.h"
#include "paired/CollectorWatch.h"
#include "platform/channel/AutostartCommand.h"
#include "platform/channel/ProgramChannel.h"
#include "platform/core/LogFile.h"
#include "platform/core/ProcessWatch.h"
#include "platform/core/Programs.h"
#include "platform/core/SystemChanges.h"
#include "watcher/AccountIds.h"
#include "watcher/Agent.h"
#include "watcher/AgentSetup.h"
#include "watcher/AnsweredApprovals.h"
#include "watcher/ArchivedSessions.h"
#include "watcher/BrokenTurns.h"
#include "watcher/Endpoint.h"
#include "watcher/Liveness.h"
#include "watcher/LoadWatch.h"
#include "watcher/Log.h"
#include "watcher/Outbox.h"
#include "watcher/SelectedSessions.h"
#include "watcher/SessionCache.h"
#include "watcher/SessionQueues.h"
#include "watcher/Summaries.h"
#include "watcher/TrackingPause.h"
#include "watcher/UsageSender.h"
#include "watcher/UsageWatch.h"
#include "watcher/WatcherStart.h"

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

Watcher::Options Watcher::systemOptions(const AppPaths &paths, bool tray)
{
    Options options;
    options.tray = tray;
    options.autostart = systemAutostart(paths, App::Watcher);
    return options;
}

Watcher::Watcher(const AppPaths &paths, Options options, QObject *parent)
    : QObject(parent), m_paths(paths), m_options(std::move(options)), m_lock(paths, App::Watcher)
{
}

Watcher::~Watcher()
{
    stop();
    if (m_logging)
        stopLoggingToFile(); // else its folder stays, in a process that runs it more than once
}

InstanceLock::Result Watcher::start()
{
    const InstanceLock::Result result = m_lock.take();
    m_error = m_lock.errorString();
    if (result != InstanceLock::Result::Taken)
        return result;
    m_logging = logToFile(m_paths.dataFolder(App::Watcher) + u"/watcher.log"_s) || m_logging;
    if (Endpoint::forgetPort(m_paths, &m_error) && startWork())
        return result;
    qCWarning(watcherLog).noquote() << "cannot start:" << m_error;
    m_channel.reset();
    m_liveness.reset();
    m_brokenTurns.reset();
    m_archivedSessions.reset();
    m_answeredApprovals.reset();
    m_selectedSessions.reset();
    m_intake.reset();
    m_queues.reset();
    m_load.reset();
    m_usage.reset();
    m_usageSender.reset();
    m_accounts.reset();
    m_outbox.reset();
    m_mover.reset();
    m_collectors.reset();
    m_ecAppLog.reset();
    m_lock.release();
    return InstanceLock::Result::Failed;
}

bool Watcher::startWork()
{
    const QDateTime now = QDateTime::currentDateTimeUtc();
    const auto config = WatcherConfig::load(m_paths, m_error);
    if (!config)
        return false;
    m_config = *config;
    m_ecAppLog.start(m_config.ecapplog, u"highraven-collector"_s, u"watcher"_s);
    m_cache = std::make_unique<SessionCache>(m_paths);
    if (!m_cache->load(now, &m_error))
        return false;
    // With a list that cannot be read there is nowhere to send events to, or to keep them for. They
    // stay in the spool until it is mended.
    m_collectors = std::make_unique<CollectorWatch>(m_paths, TokenKind::Watcher);
    if (!m_collectors->start(&m_error))
        return false;
    m_outbox = std::make_unique<Outbox>(m_paths, *m_collectors, CollectorSender::Options());
    if (!m_outbox->start(&m_error))
        return false;
    m_mover = std::make_unique<CollectorMover>(*m_collectors, machineName(m_paths));
    m_mover->start();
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
    m_usageSender = std::make_unique<UsageSender>(*m_collectors, UsageSender::Options());
    UsageWatch::Options usage;
    usage.mayLookForPrograms = maySetUpSystem(m_paths);
    m_usage = std::make_unique<UsageWatch>(m_paths, m_config, *m_accounts, usage);
    connect(m_queues.get(), &SessionQueues::sent, m_usage.get(), &UsageWatch::note);
    connect(m_usage.get(), &UsageWatch::taken, m_usageSender.get(), &UsageSender::send);
    connect(m_usage.get(), &UsageWatch::checked, m_queues.get(),
            qOverload<const QString &, const FormatCheck &>(&SessionQueues::noteFormats));
    m_load = std::make_unique<LoadWatch>(m_paths, m_config, *m_collectors, LoadWatch::Options());
    m_ui = std::make_unique<UiOpener>(m_paths, m_options.startUi);
    connect(m_ui.get(), &UiOpener::failed, this, [](const QString &why) {
        qCWarning(watcherLog).noquote() << "cannot open the UI:" << why;
    });
    m_channel = std::make_unique<ProgramChannel>(
        m_paths, App::Watcher,
        [this](const QJsonObject &request, const ProgramChannel::Answer &done) {
            answer(request, done);
        });
    if (!m_channel->listen(&m_error))
        return false;
    // Last: from here on events come.
    m_intake = std::make_unique<Intake>(m_paths, *m_queues,
                                        Intake::Options{.port = m_paths.ports().watcher});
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
    m_archivedSessions =
        std::make_unique<ArchivedSessions>(*m_cache, *m_queues, ArchivedSessions::Options());
    m_archivedSessions->start();
    m_answeredApprovals = std::make_unique<AnsweredApprovals>(
        m_paths, m_config, *m_cache, *m_queues, *m_accounts, AnsweredApprovals::Options());
    SelectedSessions::Options selected;
    // A test copy leaves the folders of the user's own apps alone.
    if (maySetUpSystem(m_paths))
        selected.places = [](const Agent &agent) { return agent.appPlaces(); };
    m_selectedSessions = std::make_unique<SelectedSessions>(m_paths, *m_cache, *m_queues, selected);
    m_selectedSessions->start();
    m_since = now;
    m_running = true;
    noteWhatToStart();
    qCInfo(watcherLog).noquote() << "started, version" << kVersion << "on port" << m_intake->port()
                                 << "with" << m_collectors->links().size() << "collectors";
    return true;
}

void Watcher::stop()
{
    if (!m_running)
        return;
    m_running = false;
    m_liveness.reset(); // what ends from here on is noticed at the next start
    m_brokenTurns.reset();
    m_archivedSessions.reset();
    m_answeredApprovals.reset();
    m_intake->stopTaking(m_onPurpose ? Intake::Stop::OnPurpose : Intake::Stop::Ending);
    // What the intake gave before that is still on its way here.
    QCoreApplication::sendPostedEvents(m_intake.get());
    if (!m_queues->isIdle()) {
        QEventLoop loop;
        connect(m_queues.get(), &SessionQueues::becameIdle, &loop, &QEventLoop::quit);
        QTimer::singleShot(kStopTime, &loop, &QEventLoop::quit);
        loop.exec();
    }
    m_selectedSessions.reset(); // it notes for the next start what was new in the last events
    const int left = m_queues->count();
    m_intake->stop(); // spools them
    m_channel->close();
    m_summaries->cancel();
    m_load->stop();
    m_usage->stop();
    m_usageSender->stop();
    m_outbox->stop();
    qCInfo(watcherLog) << "stopped," << left << "events back in the spool";
    m_ecAppLog.reset();
}

void Watcher::quitOnPurpose()
{
    leave(true);
}

void Watcher::leave(bool onPurpose)
{
    m_onPurpose = onPurpose;
    m_leaving = true;
    QCoreApplication::quit();
}

// The entry can have been changed in the system's settings since the last time.
void Watcher::noteWhatToStart()
{
    if (!m_options.autostart)
        return;
    const bool on = m_options.autostart->state() == Autostart::State::On;
    if (QString error; !setWatcherToStart(m_paths, on ? trayProgram() : QString(), &error))
        qCWarning(watcherLog).noquote() << "cannot tell the hooks what to start:" << error;
}

bool Watcher::setAutostart(bool on, QString *error)
{
    if (!m_options.autostart || !m_options.autostart->setOn(on, error))
        return false;
    noteWhatToStart();
    return true;
}

bool Watcher::changeConfig(const WatcherConfig &before, const WatcherConfig &after, QString *error)
{
    QString why;
    const bool isWritten = WatcherConfig::change(m_paths, before, after, why);
    const auto config = isWritten ? WatcherConfig::load(m_paths, why) : std::nullopt;
    if (!config) {
        if (error)
            *error = why;
        return false;
    }
    // The queues and the summaries look at it whenever they need it.
    m_config = *config;
    if (m_queues)
        m_queues->followConfig();
    if (m_summaries)
        m_summaries->considerProgress();
    if (m_usage)
        m_usage->followConfig();
    if (m_load)
        m_load->followConfig();
    return true;
}

void Watcher::openUi()
{
    if (m_ui)
        m_ui->open();
}

void Watcher::answer(const QJsonObject &request,
                     const std::function<void(const QJsonObject &)> &done)
{
    const QString action = request.value("do"_L1).toString();
    if (action == "status"_L1) {
        done(status());
    } else if (action == "stop"_L1) {
        done({{"ok"_L1, true}});
        // Once the answer is on its way.
        QTimer::singleShot(50ms, this, &Watcher::quitOnPurpose);
    } else if (action == "giveWay"_L1) {
        // To the version with an icon, which waits for the lock. It can ask more than once.
        done({{"ok"_L1, true}});
        if (!std::exchange(m_leaving, true))
            QTimer::singleShot(50ms, this, [this] { leave(false); });
    } else if (action == "autostart"_L1) {
        done(answerAutostart(request, m_options.autostart.get()));
        noteWhatToStart();
    } else if (action == "moves"_L1) {
        answerMoves(request, done);
    } else if (action == "move"_L1) {
        answerMove(request, done);
    } else if (action == "process"_L1) {
        done(processOf(request.value("session"_L1).toString()));
    } else if (action == "summarize"_L1) {
        const bool isProgress = request.value("what"_L1).toString() == "progress"_L1;
        m_summaries->write(
            request.value("session"_L1).toString(), isProgress ? Report::Progress : Report::Summary,
            request.value("dry_run"_L1).toBool(),
            [done](const QString &summary, const QString &error) {
                done(error.isEmpty() ? QJsonObject{{"ok"_L1, true}, {"summary"_L1, summary}}
                                     : QJsonObject{{"ok"_L1, false}, {"error"_L1, error}});
            });
    } else {
        done({{"ok"_L1, false}, {"error"_L1, u"unknown"_s}});
    }
}

namespace
{

// Answers once: at the first of the signals that it is given, or at the limit. Deletes itself then.
class OneAnswer : public QObject
{
public:
    OneAnswer(QObject *parent, std::function<void(const QJsonObject &)> done,
              std::chrono::milliseconds limit, std::function<QJsonObject()> atLimit)
        : QObject(parent), m_done(std::move(done))
    {
        QTimer::singleShot(limit, this, [this, atLimit] { give(atLimit()); });
    }
    void give(const QJsonObject &answer)
    {
        if (std::exchange(m_given, true))
            return;
        m_done(answer);
        deleteLater();
    }

private:
    std::function<void(const QJsonObject &)> m_done;
    bool m_given = false;
};

} // namespace

void Watcher::answerMoves(const QJsonObject &request,
                          const std::function<void(const QJsonObject &)> &done)
{
    const auto moves = [this] {
        return QJsonObject{{"ok"_L1, true}, {"moves"_L1, m_mover->status()}};
    };
    // Once the look has ended, or after a while all the same: a collector that is off takes the
    // limit of a request to answer.
    auto *answer = new OneAnswer(this, done, 20s, moves);
    connect(m_mover.get(), &CollectorMover::looked, answer, [this, answer, moves] {
        if (!m_mover->isLooking())
            answer->give(moves());
    });
    const QString typed = request.value("address"_L1).toString();
    if (typed.isEmpty()) {
        m_mover->lookNow();
    } else if (const auto place = HostPort::parse(typed, m_paths.ports().collector)) {
        m_mover->lookAt(*place);
    } else {
        answer->give({{"ok"_L1, false}, {"error"_L1, u"\"%1\" is no address"_s.arg(typed)}});
        return;
    }
    if (!m_mover->isLooking()) // none is silent: there is nothing to look for
        answer->give(moves());
}

void Watcher::answerMove(const QJsonObject &request,
                         const std::function<void(const QJsonObject &)> &done)
{
    const auto from = Fingerprint::fromString(request.value("from"_L1).toString());
    const auto to = Fingerprint::fromString(request.value("to"_L1).toString());
    const CollectorLink *old = from ? m_collectors->link(*from) : nullptr;
    if (!old || !to) {
        done({{"ok"_L1, false}, {"error"_L1, u"no such collector"_s}});
        return;
    }
    const QString name = old->name();
    auto *answer = new OneAnswer(this, done, 60s, [this] {
        QString why = m_mover->lastError();
        if (why.isEmpty())
            why = u"the new collector does not answer yet: this computer moves once it does"_s;
        return QJsonObject{{"ok"_L1, false}, {"error"_L1, why}};
    });
    connect(m_mover.get(), &CollectorMover::moved, answer,
            [answer, name](const QString &before, const QString &now) {
                if (before == name)
                    answer->give({{"ok"_L1, true}, {"to"_L1, now}});
            });
    connect(m_mover.get(), &CollectorMover::failed, answer,
            [answer, name](const QString &before, const QString &why) {
                if (before == name)
                    answer->give({{"ok"_L1, false}, {"error"_L1, why}});
            });
    if (QString error; !m_mover->accept(*from, *to, &error))
        answer->give({{"ok"_L1, false}, {"error"_L1, error}});
}

QJsonObject Watcher::processOf(const QString &session) const
{
    const CachedSession *known = m_cache->find(session);
    if (!known || !known->process)
        return {{"ok"_L1, false},
                {"error"_L1, known ? u"it is not known which process runs the session"_s
                                   : u"no such session runs on this computer"_s}};
    return {{"ok"_L1, true},
            {"id"_L1, known->process->id},
            {"started"_L1, known->process->started},
            {"place"_L1, known->process->place}};
}

QJsonObject Watcher::status() const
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
            {"moves"_L1, m_mover->status()},
            {"unreadable"_L1, m_queues->formats().toJson()},
            {"usage"_L1,
             QJsonObject{{"on"_L1, m_config.usage.read}, {"accounts"_L1, m_usage->status()}}},
            {"sends_load"_L1, m_config.sendLoad},
            {"summaries"_L1, QJsonObject{{"automatic"_L1, m_config.summaries.automatic},
                                         {"running"_L1, m_summaries->running()},
                                         {"waiting"_L1, m_summaries->waiting()},
                                         {"last_sent"_L1, toText(m_summaries->lastSent())},
                                         {"last_error"_L1, m_summaries->lastError()}}},
            {"progress"_L1,
             QJsonObject{{"automatic"_L1, m_config.progress.automatic},
                         {"last_sent"_L1, toText(m_summaries->lastSent(Report::Progress))},
                         {"last_error"_L1, m_summaries->lastError(Report::Progress)}}}};
}

} // namespace highraven
