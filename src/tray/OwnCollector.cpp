#include "tray/OwnCollector.h"

#include "paired/PairedList.h"
#include "platform/channel/StopProgram.h"
#include "protocol/Time.h"
#include "secure/LocalPairing.h"
#include "secure/SecureRandom.h"
#include "tray/CollectorProcess.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QLocale>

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

// What it is while it runs. A secondary only waits for its primary to be away, which is what its
// user should read, and not that a collector runs here. One that copies no more says so in a line
// of its own.
QString runningLine(const CollectorRoleFile &role, const QJsonObject &status)
{
    const QJsonObject copy = status.value("copy"_L1).toObject();
    const QString primary = copy.value("primary"_L1).toString(role.primary);
    const bool standsIn = role.role == CollectorRole::Secondary && !primary.isEmpty() &&
                          copy.value("state"_L1) != "revoked"_L1;
    const QString line = standsIn
                             ? Tr::tr("Stands in for %1 when it cannot be reached").arg(primary)
                             : Tr::tr("Sessions kept on this computer: running");
    const qint64 others = status.value("other_machines"_L1).toInteger();
    return line + (others == 1  ? Tr::tr(", 1 other computer reports to it")
                   : others > 1 ? Tr::tr(", %1 other computers report to it").arg(others)
                                : QString());
}

// One that answers.
void addRunning(TrayView &view, const CollectorRoleFile &role, const QJsonObject &status)
{
    using Health = TrayView::Health;
    view.lines << runningLine(role, status);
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
    // docs/protocol.md, "Stepping down".
    const QJsonObject stepDown = status.value("step_down"_L1).toObject();
    if (const QJsonObject by = stepDown.value("replaced_by"_L1).toObject(); !by.isEmpty()) {
        view.lines << (stepDown.value("then"_L1) == "secondary"_L1
                           ? Tr::tr("This computer's collector has stepped down for \"%1\", and "
                                    "becomes its secondary")
                           : Tr::tr("This computer's collector has stepped down for \"%1\", and "
                                    "is turned off"))
                          .arg(by.value("name"_L1).toString());
        worsen(view, Health::Waiting);
    }
    for (const QJsonValue question : stepDown.value("questions"_L1).toArray()) {
        const QString name = question["name"_L1].toString();
        const Time since = timeFromText(question["since"_L1].toString());
        view.lines << (isSet(since)
                           ? Tr::tr("\"%1\" took the place of this computer's collector on %2")
                                 .arg(name,
                                      QLocale().toString(
                                          QDateTime::fromStdTimePoint(since).toLocalTime().date(),
                                          QLocale::ShortFormat))
                           : Tr::tr("\"%1\" asks to become the primary in place of this "
                                    "computer's collector")
                                 .arg(name));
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
    m_afterStepDown.setSingleShot(true);
    m_afterStepDown.callOnTimeout(this, [this] {
        moveAfterSteppingDown();
        m_role = readCollectorRole(m_paths);
        qInfo("this computer's collector stepped down, and is %s now",
              m_role.role == CollectorRole::Off ? "off" : "a secondary");
        if (m_role.role == CollectorRole::Off) {
            m_startAfterStop = false;
            m_starter.stop();
        } else {
            restart();
        }
        emit changed();
    });
    connect(&m_starter, &CollectorStarter::changed, this, &OwnCollector::followStepDown);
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
    // The app of today has the same entry, so on a new computer it says nothing.
    const bool wasThere = QFile::exists(m_paths.configFile(App::Collector)) || wasUsed();
    before.startsAtSignIn =
        wasThere && (atSignIn == Autostart::State::On || atSignIn == Autostart::State::Other);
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
    // once, as the click was its yes (docs/protocol.md, "A computer moving"): Watcher makes the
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

void OwnCollector::followStepDown()
{
    const QJsonObject stepDown = m_starter.status().value("step_down"_L1).toObject();
    if (!stepDown.contains("replaced_by"_L1) || m_afterStepDown.isActive())
        return;
    // Once: then the role is the one that the collector wrote.
    const CollectorRoleFile file = readCollectorRole(m_paths);
    if (file.error.isEmpty() && file.role != m_role.role &&
        m_starter.state() != CollectorStarter::State::Service)
        m_afterStepDown.start(m_options.afterSteppingDown);
}

// The yes on the old primary was its owner's, so this computer moves to the new one at once, as
// Make This the Primary gives it on the new one (docs/protocol.md, "Stepping down"): Watcher
// makes the move as soon as it finds the new one, which the old one names in `moved`.
void OwnCollector::moveAfterSteppingDown()
{
    const QJsonObject by = m_starter.status().value("step_down"_L1)["replaced_by"_L1].toObject();
    const auto to = Fingerprint::fromString(by.value("fingerprint"_L1).toString());
    QString problem;
    const auto local = LocalPairing::read(m_paths.dataFolder(App::Collector), &problem);
    if (!to || !local)
        return;
    const PairedList list(m_paths);
    const auto content = list.load(&problem);
    if (!content || !content->find(local->fingerprint))
        return; // this computer does not report to it
    const bool done = list.change(
        [&local, &to](PairedList::Content &now) {
            now.moving.removeIf(
                [&local](const auto &one) { return one.from == local->fingerprint; });
            now.moving.append({local->fingerprint, *to, secureRandom(32).toHex()});
        },
        &problem);
    if (!done)
        qWarning("cannot note the move of this computer: %s", qPrintable(problem));
}

QString OwnCollector::stepDownQuestion() const
{
    const QJsonArray questions = m_starter.status().value("step_down"_L1)["questions"_L1].toArray();
    return questions.isEmpty() ? QString() : questions.first()["name"_L1].toString();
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
    view.withCollector = true;
    if (m_starter.isStopping()) {
        view.lines << Tr::tr("Sessions kept on this computer: stopping...");
        view.health = Health::Starting;
        return view;
    }
    switch (m_starter.state()) {
    case State::Off:
        view.lines << Tr::tr("Sessions kept on this computer: off");
        view.health = Health::Waiting;
        break;
    case State::Starting:
        view.lines << Tr::tr("Sessions kept on this computer: starting...");
        view.health = Health::Starting;
        break;
    case State::Running:
    case State::Found:
        if (m_starter.status().isEmpty()) {
            view.lines << runningLine(m_role, {});
            view.health = Health::Starting;
        } else {
            addRunning(view, m_role, m_starter.status());
        }
        break;
    case State::Waiting:
        view.lines << Tr::tr(
                          "Keeping the sessions on this computer stopped, and starts again in %1")
                          .arg(inTime(m_starter.pause()));
        if (!m_starter.reason().isEmpty())
            view.lines << m_starter.reason();
        view.health = Health::Trouble;
        break;
    case State::Service:
        view.lines << Tr::tr("The sessions are kept here by a service");
        break;
    }
    return view;
}

TrayView joinedView(const TrayView &first, const TrayView &second)
{
    return {.health = std::max(first.health, second.health),
            .lines = first.lines + second.lines,
            .withCollector = first.withCollector || second.withCollector};
}

} // namespace highraven
