#include "collector/StatusCommand.h"

#include "collector/OwnerConnection.h"
#include "platform/core/Console.h"
#include "protocol/Machine.h"
#include "protocol/Session.h"

#include <QDir>
#include <QJsonArray>

namespace highraven
{

using namespace Qt::StringLiterals;

int printCollectorStatus(const AppPaths &paths)
{
    const QString folder = QDir::toNativeSeparators(paths.dataFolder(App::Collector));
    OwnerConnection collector(paths);
    const PinnedAnswer health = collector.ask("GET", "/healthz");
    if (health.status == 0) {
        printLine(u"not running: %1 (data in %2)"_s.arg(collector.error(), folder));
        return 1;
    }
    const QJsonObject about = health.json().value_or(QJsonObject());
    if (health.status != 200) {
        // It has another secret than the file that is here.
        printLine(u"it runs at %1, and refuses this command: %2"_s.arg(
            collector.place(), about.value("message"_L1).toString()));
        return 1;
    }
    printLine(u"running: \"%1\", version %2, at %3 (data in %4)"_s.arg(
        about.value("name"_L1).toString(), about.value("version"_L1).toString(), collector.place(),
        folder));

    int working = 0;
    int waiting = 0;
    const QJsonArray sessions = collector.ask("GET", "/sessions")
                                    .json()
                                    .value_or(QJsonObject())
                                    .value("sessions"_L1)
                                    .toArray();
    for (const auto &value : sessions) {
        const Session session = Session::fromJson(value.toObject());
        working += session.state == SessionState::Working ? 1 : 0;
        waiting += session.state == SessionState::NeedsInput && !session.isSetAside() ? 1 : 0;
    }
    printLine(u"%1 sessions: %2 working, %3 waiting for input"_s.arg(sessions.size())
                  .arg(working)
                  .arg(waiting));
    const QJsonObject machines = collector.ask("GET", "/machines").json().value_or(QJsonObject());
    const auto pairing =
        PairingState::fromJson(collector.ask("GET", "/pairing").json().value_or(QJsonObject()));
    printLine(u"%1 paired machines%2"_s.arg(machines.value("machines"_L1).toArray().size())
                  .arg(pairing.isOpen ? u", and open for pairing"_s : QString()));
    return 0;
}

} // namespace highraven
