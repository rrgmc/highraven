#pragma once

// What the tests of secondaries as the real programs share: the machine's list of collectors, its
// tokens, a collector made a secondary, and what a collector says of sessions.
#include "CollectorPrograms.h"
#include "paired/PairedList.h"
#include "protocol/ProtocolVersion.h"
#include "secure/PinnedClient.h"

#include <QEventLoop>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <chrono>
#include <memory>
#include <optional>

namespace highraven::testing
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

inline const QJsonObject kGitHub{
    {"host"_L1, "github.com"_L1}, {"kind"_L1, "github"_L1}, {"token"_L1, "SECRET-1"_L1}};

// The machine's list of collectors.
inline PairedList::Content listOf(const Machine &machine)
{
    QString error;
    const auto content = PairedList(machine.paths()).load(&error);
    if (!content)
        qWarning("no list: %s", qPrintable(error));
    return content.value_or(PairedList::Content());
}

// The collector of that name in it.
inline std::optional<KnownCollector> knownOf(const Machine &machine, const QString &name)
{
    const PairedList::Content content = listOf(machine);
    for (const KnownCollector &known : content.collectors) {
        if (known.name == name)
            return known;
    }
    return std::nullopt;
}

// Asks the collector with one of the machine's tokens, as its programs do.
inline PinnedAnswer askAs(const KnownCollector &known, const QByteArray &token,
                          const CollectorProgram &collector, const QByteArray &method,
                          const QByteArray &path, const QJsonObject &body = {})
{
    PinnedClient client(known.id);
    client.setAddress(u"127.0.0.1"_s, collector.port());
    client.setToken(token);
    client.setHeader(kProtocolHeader, QByteArray::number(protocolVersion()));
    PinnedAnswer answer;
    QEventLoop loop;
    QObject::connect(client.send(method, path, body, 30s), &PinnedReply::finished, &loop,
                     [&](const PinnedAnswer &given) {
                         answer = given;
                         loop.quit();
                     });
    loop.exec();
    return answer;
}

// The owner's command, `machines allow-secondary` or `machines deny-secondary`. What it says when
// it fails.
inline QString allowSecondary(const CollectorProgram &collector, const QString &machine,
                              bool isAllowed = true)
{
    const QString word = isAllowed ? u"allow-secondary"_s : u"deny-secondary"_s;
    Program command(u"highraven-collector"_s, collector.command({u"machines"_s, word, machine}));
    if (!command.run())
        return u"did not run"_s;
    return command.process().exitCode() == 0
               ? QString()
               : QString::fromUtf8(command.errorOutput() + command.output());
}

// What the machine's app does to let its collector be a secondary (docs/protocol.md, "A
// secondary's token"): it asks with its UI's token, and keeps the answer in its list.
inline QString takeToken(const Machine &machine, const CollectorProgram &collector,
                         const QString &name)
{
    const auto known = knownOf(machine, name);
    if (!known)
        return u"not in the list"_s;
    const PinnedAnswer answer =
        askAs(*known, known->uiToken, collector, "POST", "/machines/this/secondary");
    const QByteArray token =
        answer.json().value_or(QJsonObject())["collector_token"_L1].toString().toLatin1();
    if (token.isEmpty())
        return u"no token: %1 %2"_s.arg(answer.status).arg(QString::fromUtf8(answer.body));
    QString error;
    const bool kept = PairedList(machine.paths())
                          .change(
                              [&](PairedList::Content &now) {
                                  if (KnownCollector *found = now.find(known->id))
                                      found->collectorToken = token;
                              },
                              &error);
    return kept ? QString() : error;
}

// The machine's collector, made a secondary of the primary that the machine is paired with.
inline QString makeSecondary(CollectorProgram &collector, const Machine &machine,
                             const CollectorProgram &primary, const QString &primaryName,
                             bool otherComputers)
{
    QString error = allowSecondary(primary, machine.name());
    if (error.isEmpty())
        error = takeToken(machine, primary, primaryName);
    if (!error.isEmpty())
        return error;
    const auto known = knownOf(machine, primaryName);
    if (!known)
        return u"the primary is not in the list"_s;
    collector.extra = {{"role"_L1, "secondary"_L1},
                       {"primary"_L1, QJsonObject{{"name"_L1, primaryName},
                                                  {"fingerprint"_L1, known->id.toString()}}}};
    if (otherComputers)
        collector.extra.insert("other_computers"_L1, true);
    return collector.start() ? QString() : u"did not start"_s;
}

// The machine's Watcher, in the foreground: so the test ends it, and on macOS "start" would start
// the app, which keeps the collector of the machine's folder.
inline std::unique_ptr<Program> runWatcher(const Machine &machine)
{
    auto watcher = machine.command({u"run"_s});
    watcher->start();
    if (!watcher->waitForOutput("running for"))
        qWarning("Watcher did not start: %s", watcher->errorOutput().constData());
    return watcher;
}

inline QJsonArray categoriesOf(const CollectorProgram &collector)
{
    return collector.ask("GET", "/categories")["categories"_L1].toArray();
}

inline QJsonObject sessionOf(const CollectorProgram &collector, const QString &session)
{
    return collector.ask("GET", "/sessions/claude:" + session.toUtf8());
}

inline bool isArchived(const CollectorProgram &collector, const QString &session)
{
    return sessionOf(collector, session)["archived"_L1].toBool();
}

inline qint64 categoryOf(const CollectorProgram &collector, const QString &session)
{
    return sessionOf(collector, session)["category"_L1]["id"_L1].toInteger(-1);
}

// As the computer's own UI does.
inline int mark(const CollectorProgram &collector, const QString &session, const QByteArray &what,
                const QJsonObject &body)
{
    return askCollector(collector.paths(), "PUT",
                        "/sessions/claude:" + session.toUtf8() + "/" + what, body)
        .status;
}

inline QStringList sessionsOf(const CollectorProgram &collector)
{
    QStringList ids;
    const QJsonArray all = collector.ask("GET", "/sessions?archived=1")["sessions"_L1].toArray();
    for (const QJsonValue &session : all)
        ids.append(session["id"_L1].toString().section(u':', 1));
    ids.sort();
    return ids;
}

inline QJsonObject fileOf(const CollectorProgram &collector)
{
    QFile file(collector.paths().configFile(App::Collector));
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object()
                                          : QJsonObject();
}

// At the port that it had, which the app's config.json names, so that the others find it again.
inline bool restart(CollectorProgram &collector)
{
    if (!collector.stop())
        return false;
    QJsonObject config = fileOf(collector);
    config.insert("port"_L1, collector.port());
    return write(collector.paths().configFile(App::Collector), config) && collector.startAsItIs();
}

// The switch, as the page Collector turns it with Save and Restart: through the owner's
// /settings/own, then a restart.
inline QString turnOthers(CollectorProgram &collector, bool on)
{
    const PinnedAnswer answer =
        askCollector(collector.paths(), "PUT", "/settings/own", {{"other_computers"_L1, on}});
    const QJsonObject json = answer.json().value_or(QJsonObject());
    if (answer.status != 200 || !json["restart"_L1].toBool())
        return u"not changed: %1 %2"_s.arg(answer.status).arg(QString::fromUtf8(answer.body));
    return restart(collector) ? QString() : u"did not start again"_s;
}

} // namespace highraven::testing
