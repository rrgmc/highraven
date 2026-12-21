#include "tray/OwnCollector.h"

#include "paired/PairedList.h"
#include "platform/channel/StopProgram.h"
#include "secure/LocalPairing.h"
#include "secure/SecureRandom.h"
#include "tray/CollectorProcess.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>

#include <algorithm>
#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

struct Tr {
    Q_DECLARE_TR_FUNCTIONS(highraven::OwnCollector)
};

QString inTime(std::chrono::milliseconds pause)
{
    const qint64 seconds = std::chrono::duration_cast<std::chrono::seconds>(pause).count();
    if (seconds < 90)
        return Tr::tr("%n s", nullptr, int(std::max<qint64>(seconds, 1)));
    return Tr::tr("%n min", nullptr, int((seconds + 30) / 60));
}

void worsen(TrayView &view, TrayView::Health health)
{
    view.health = std::max(view.health, health);
}

// One that answers.
void addRunning(TrayView &view, const QJsonObject &status)
{
    using Health = TrayView::Health;
    const qint64 others = status.value("other_machines"_L1).toInteger();
    view.lines << (others > 0
                       ? Tr::tr(
                             "This computer's collector: running, %n other computers report to it",
                             nullptr, int(others))
                       : Tr::tr("This computer's collector: running"));
    // What waits on me, whichever computer it runs on (docs/milestones.md, "Depends on me, or
    // not").
    if (const qint64 yours = status.value("depend_on_you"_L1).toInteger(); yours > 0)
        view.lines << (yours == 1 ? Tr::tr("1 session depends on you")
                                  : Tr::tr("%1 sessions depend on you").arg(yours));
    if (status.value("pairing"_L1).toBool())
        view.lines << Tr::tr("This computer's collector is open for pairing");
    // A secondary that its primary took back, or removed (docs/one-app.md, "Becoming a secondary").
    if (const QJsonObject copy = status.value("copy"_L1).toObject();
        copy.value("state"_L1) == "revoked"_L1) {
        view.lines << Tr::tr("This computer's collector copies from \"%1\" no more")
                          .arg(copy.value("primary"_L1).toString());
        worsen(view, Health::Waiting);
    }
    if (!status.value("ntfy_error"_L1).toString().isEmpty()) {
        view.lines << Tr::tr("The last notice did not reach ntfy");
        worsen(view, Health::Waiting);
    }
    if (const QString error = status.value("last_error"_L1).toString(); !error.isEmpty()) {
        view.lines << error;
        worsen(view, Health::Trouble);
    }
}

} // namespace

OwnCollector::OwnCollector(const AppPaths &paths, Options options, QObject *parent)
    : QObject(parent),
      m_paths(paths),
      m_options(std::move(options)),
      m_role(readCollectorRole(paths)),
      m_starter(paths, m_options.starter)
{
    if (!m_role.error.isEmpty())
        qWarning("%s", qPrintable(m_role.error));
    connect(&m_starter, &CollectorStarter::changed, this, [this] {
        // A secondary follows its computer to a new primary by itself, and says so in its file
        // (docs/protocol.md, "The secondaries move").
        if (m_role.role == CollectorRole::Secondary) {
            if (CollectorRoleFile now = readCollectorRole(m_paths); now.error.isEmpty())
                m_role = std::move(now);
        }
        emit changed();
    });
    connect(&m_starter, &CollectorStarter::stopped, this, [this](const QString &error) {
        if (!error.isEmpty())
            qWarning("the collector: %s", qPrintable(error));
        if (std::exchange(m_startAfterStop, false))
            startIfWanted();
    });
    m_afterEnd.setSingleShot(true);
    m_afterEnd.callOnTimeout(this, &OwnCollector::startIfWanted);
    if (!m_role.stated && m_role.error.isEmpty())
        firstStart();
    startIfWanted();
}

// docs/one-app.md, "From the two apps of today".
void OwnCollector::firstStart()
{
    const std::unique_ptr<Autostart> entry =
        m_options.oldSignIn ? m_options.oldSignIn() : systemAutostart(m_paths, App::Collector);
    const Autostart::State atSignIn = entry ? entry->state() : Autostart::State::Off;
    CollectorBefore before;
    before.startsAtSignIn = atSignIn == Autostart::State::On || atSignIn == Autostart::State::Other;
    before.service = m_options.starter.hasService ? m_options.starter.hasService()
                                                  : hasCollectorService(m_paths);
    // As one that the collector's own app of 0.4.0 runs still.
    before.runs = !before.service && isProgramRunning(m_paths, App::Collector);
    const CollectorRole role = roleFromBefore(before);
    qInfo("the first start: this computer's collector %s, so it is %s",
          before.service          ? "is a service"
          : before.startsAtSignIn ? "started at sign-in"
          : before.runs           ? "runs"
                                  : "did not start by itself",
          role == CollectorRole::Off ? "off" : "the primary");
    QString error;
    if (!writeCollectorRole(m_paths, role, &error, RoleWrite::Always)) {
        // For now; the next start tries again, with the entry still there.
        qWarning("cannot keep the collector's role: %s", qPrintable(error));
        m_role.role = role;
        return;
    }
    m_role = readCollectorRole(m_paths);
    if (atSignIn != Autostart::State::Off && !entry->setOn(false, &error))
        qWarning("cannot take the collector's own entry at sign-in away: %s", qPrintable(error));
    if (role != CollectorRole::Off && before.startsAtSignIn && m_options.appToSignIn &&
        !m_options.appToSignIn(&error))
        qWarning("cannot start the app at sign-in: %s", qPrintable(error));
}

void OwnCollector::startIfWanted()
{
    if (m_role.role != CollectorRole::Off && m_role.error.isEmpty())
        m_starter.start(); // nothing when it has started already
}

bool OwnCollector::setRole(CollectorRole role, QString *error)
{
    if (!writeCollectorRole(m_paths, role, error))
        return false;
    m_role = readCollectorRole(m_paths);
    if (role == CollectorRole::Off) {
        m_startAfterStop = false;
        m_starter.stop();
    } else if (m_starter.isStopping()) {
        m_startAfterStop = true;
    } else {
        startIfWanted();
    }
    emit changed();
    return true;
}

bool OwnCollector::becomeSecondary(const QString &primaryName, const QString &primaryId,
                                   QString *error)
{
    const bool wasOff = m_role.role == CollectorRole::Off;
    if (!writeSecondaryRole(m_paths, primaryName, primaryId, error))
        return false;
    m_role = readCollectorRole(m_paths);
    // A collector that runs reads its role only as it starts.
    if (!wasOff)
        restart();
    else if (m_starter.isStopping())
        m_startAfterStop = true;
    else
        startIfWanted();
    emit changed();
    return true;
}

bool OwnCollector::becomePrimary(QString *error)
{
    if (m_role.role != CollectorRole::Secondary) {
        if (error)
            *error = Tr::tr("This computer's collector is not a secondary.");
        return false;
    }
    // As the file says now: it may have followed this computer to another primary.
    const auto old = Fingerprint::fromString(readCollectorRole(m_paths).primaryId);
    if (!writePrimaryRole(m_paths, QDateTime::currentDateTimeUtc(), error))
        return false;
    m_role = readCollectorRole(m_paths);
    // Its own dashboard follows it, as the old primary may be gone. This computer moves to it at
    // once, as the click was its yes (docs/protocol.md, "A computer moving"): Reporter makes the
    // move once it answers as the primary, and the old one leaves the list then.
    QString problem;
    const PairedList list(m_paths);
    const auto local = LocalPairing::read(m_paths.dataFolder(App::Collector), &problem);
    auto content = local ? list.load(&problem) : std::nullopt;
    if (content && content->find(local->fingerprint) &&
        !list.change(
            [&local, &old](PairedList::Content &now) {
                now.makeMain(local->fingerprint);
                if (old && now.find(*old)) {
                    now.moving.removeIf([&old](const auto &one) { return one.from == *old; });
                    now.moving.append({*old, local->fingerprint, secureRandom(32).toHex()});
                }
            },
            &problem))
        content.reset();
    if (!content)
        qWarning("cannot make this computer's collector its main one: %s", qPrintable(problem));
    restart();
    emit changed();
    return true;
}

bool OwnCollector::wasUsed() const
{
    return QFile::exists(QDir(m_paths.dataFolder(App::Collector)).filePath(u"collector.db"_s));
}

void OwnCollector::restart()
{
    if (m_role.role == CollectorRole::Off || m_starter.state() == CollectorStarter::State::Service)
        return;
    m_startAfterStop = true;
    m_starter.stop();
}

void OwnCollector::stopNow()
{
    m_afterEnd.stop();
    m_startAfterStop = false;
    if (m_starter.state() != CollectorStarter::State::Off &&
        !m_starter.stopNow(m_options.stopAtEnd))
        qWarning("the collector has not stopped within %lld ms",
                 qlonglong(m_options.stopAtEnd.count()));
}

void OwnCollector::sessionEnds()
{
    qInfo("the session ends, and so does this computer's collector");
    stopNow();
    m_afterEnd.start(m_options.afterCancelledEnd);
}

bool OwnCollector::canPair() const
{
    using State = CollectorStarter::State;
    const State state = m_starter.state();
    const QJsonObject status = m_starter.status();
    return m_role.role != CollectorRole::Off && !m_starter.isStopping() &&
           (state == State::Running || state == State::Found) && !status.isEmpty() &&
           !status.value("local_only"_L1).toBool();
}

void OwnCollector::refresh()
{
    if (m_role.role != CollectorRole::Off)
        m_starter.refresh();
}

TrayView OwnCollector::view() const
{
    using Health = TrayView::Health;
    using State = CollectorStarter::State;
    TrayView view{.health = Health::Good, .lines = {}};
    if (!m_role.error.isEmpty()) {
        view.lines << Tr::tr("Cannot read the collector's config.json");
        view.health = Health::Trouble;
        return view;
    }
    if (m_role.role == CollectorRole::Off)
        return view;
    if (m_starter.isStopping()) {
        view.lines << Tr::tr("This computer's collector: stopping...");
        view.health = Health::Starting;
        return view;
    }
    switch (m_starter.state()) {
    case State::Off:
        view.lines << Tr::tr("This computer's collector: off");
        view.health = Health::Waiting;
        break;
    case State::Starting:
        view.lines << Tr::tr("This computer's collector: starting...");
        view.health = Health::Starting;
        break;
    case State::Running:
    case State::Found:
        if (m_starter.status().isEmpty()) {
            view.lines << Tr::tr("This computer's collector: running");
            view.health = Health::Starting;
        } else {
            addRunning(view, m_starter.status());
        }
        break;
    case State::Waiting:
        view.lines << Tr::tr("This computer's collector stopped, and starts again in %1")
                          .arg(inTime(m_starter.pause()));
        if (!m_starter.reason().isEmpty())
            view.lines << m_starter.reason();
        view.health = Health::Trouble;
        break;
    case State::Service:
        view.lines << Tr::tr("This computer's collector runs as a service");
        break;
    }
    return view;
}

TrayView joinedView(const TrayView &first, const TrayView &second)
{
    return {.health = std::max(first.health, second.health), .lines = first.lines + second.lines};
}

} // namespace highraven
