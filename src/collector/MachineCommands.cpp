#include "collector/MachineCommands.h"

#include "collector/OwnerConnection.h"
#include "platform/core/Console.h"
#include "platform/core/LineReader.h"
#include "protocol/Json.h"
#include "protocol/Machine.h"
#include "qrcode/QrCode.h"
#include "secure/PairingLink.h"

#include <QDateTime>
#include <QEventLoop>
#include <QTimer>

#include <algorithm>
#include <optional>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

int failed(const QString &why)
{
    printErrorLine(why);
    return 1;
}

int notAnswered(const OwnerConnection &collector)
{
    return failed(u"the collector does not answer: %1"_s.arg(collector.error()));
}

QString messageOf(const PinnedAnswer &answer)
{
    return answer.json().value_or(QJsonObject()).value("message"_L1).toString();
}

QString closedBecause(const QString &why)
{
    if (why == "expired"_L1)
        return u"the five minutes are over, and no machine was paired"_s;
    if (why == "too_many_tries"_L1)
        return u"too many machines asked, so pairing was closed. Run the command again if it was "
               "you"_s;
    return u"pairing was closed"_s;
}

// The user at the collector, from "open" to "paired".
class PairingTalk : public QObject
{
public:
    explicit PairingTalk(const AppPaths &paths) : m_collector(paths)
    {
        m_poll.setInterval(500ms);
        connect(&m_poll, &QTimer::timeout, this, [this] { look("GET"); });
        connect(&m_input, &LineReader::line, this, &PairingTalk::takeLine);
        connect(&m_input, &LineReader::ended, this, [this] { takeLine(u"n"_s); });
    }

    int run()
    {
        look("POST");
        if (m_code)
            return *m_code;
        printLine(u"Open for pairing for five minutes. On the other machine, choose \"Connect to a "
                  "collector\" in the menu of its collector or in High Raven, or run: "
                  "highraven-collector connect"_s);
        const QStringList code = pairingCodeLines(m_link, terminalColumns());
        if (!code.isEmpty())
            printTerminalLines(code);
        m_poll.start();
        m_loop.exec();
        return *m_code;
    }

private:
    void look(const QByteArray &method)
    {
        // Waiting for an answer runs the event loop, and so can the next look.
        if (m_isAsking)
            return;
        m_isAsking = true;
        const PinnedAnswer answer = m_collector.ask(method, "/pairing");
        m_isAsking = false;
        if (answer.status == 0)
            end(notAnswered(m_collector));
        else if (answer.status != 200)
            end(failed(messageOf(answer)));
        else
            take(PairingState::fromJson(answer.json().value_or(QJsonObject())));
    }

    void take(const PairingState &state)
    {
        const PairingState::Request &request = state.request;
        m_link = state.link;
        if (request.id != m_shown.id) {
            if (!m_shown.id.isEmpty() && request.id.isEmpty() && state.isOpen)
                printLine(u"\"%1\" has left."_s.arg(m_shown.machine));
            m_shown = request;
            m_numbersMatch = false;
            if (!request.id.isEmpty()) {
                m_machine = request.machine;
                m_isViewer = request.isViewer;
                printLine((m_isViewer
                               ? u"\"%1\", a phone or tablet, wants to connect as a viewer. Its "
                                 "number must be: %2"_s
                               : u"\"%1\" wants to connect. Its number must be: %2"_s)
                              .arg(request.machine, request.number));
                printLine(u"Does it show the same number? (y/n)"_s);
                m_input.ask();
            }
        }
        if (state.isOpen || !request.id.isEmpty())
            return;
        if (state.whyClosed == "paired"_L1) {
            printLine((m_isViewer ? u"\"%1\" is paired. It sees every session, can archive one and "
                                    "set its category, and gets the tokens for GitHub and GitLab."_s
                                  : u"\"%1\" is paired. It sees every session, and gets the tokens "
                                    "for GitHub and GitLab."_s)
                          .arg(m_machine));
            end(0);
        } else {
            end(failed(closedBecause(state.whyClosed)));
        }
    }

    void takeLine(const QString &line)
    {
        if (m_code || m_shown.id.isEmpty())
            return;
        const QString answer = line.toLower();
        const bool isYes = answer == "y"_L1 || answer == "yes"_L1;
        if (!isYes && answer != "n"_L1 && answer != "no"_L1) {
            printLine(u"Please answer y or n."_s);
            m_input.ask();
            return;
        }
        // A second question, for a machine that asks to work as a secondary too.
        if (isYes && m_shown.asksSecondary && !m_numbersMatch) {
            m_numbersMatch = true;
            printLine(u"Let \"%1\" work as a secondary? It gets a copy of the settings, with the "
                      "tokens for GitHub and GitLab. If it is lost, revoke them there. (y/n)"_s.arg(
                          m_shown.machine));
            m_input.ask();
            return;
        }
        // To the second question, a no is still a yes to the numbers.
        const bool allows = isYes || m_numbersMatch;
        const bool secondary = m_numbersMatch && isYes;
        // Between two looks: each waits for its answer.
        if (m_isAsking) {
            QTimer::singleShot(50ms, this, [this, line] { takeLine(line); });
            return;
        }
        m_isAsking = true;
        const PinnedAnswer given =
            m_collector.ask("PUT", "/pairing/" + m_shown.id.toUtf8(),
                            {{"allow"_L1, allows}, {"secondary"_L1, secondary}});
        m_isAsking = false;
        if (given.status == 0) {
            end(notAnswered(m_collector));
        } else if (given.status != 200) {
            printLine(u"That request is over."_s);
        } else if (secondary) {
            printLine(u"Allowed, as a secondary too. Now say there too that the numbers match."_s);
        } else if (allows) {
            printLine(u"Allowed. Now say there too that the numbers match."_s);
        } else {
            printLine(u"Refused."_s);
        }
    }

    void end(int code)
    {
        m_poll.stop();
        if (!m_code)
            m_code = code;
        m_loop.quit();
    }

    OwnerConnection m_collector;
    LineReader m_input;
    QTimer m_poll;
    QEventLoop m_loop;
    std::optional<int> m_code;
    PairingState::Request m_shown;
    QString m_link;              // for a phone or tablet
    bool m_numbersMatch = false; // and now it asks whether it may be a secondary
    QString m_machine;           // the last one that asked, and whether it is a viewer
    bool m_isViewer = false;
    bool m_isAsking = false;
};

// Nothing when the collector does not answer.
std::optional<QList<Machine>> machinesOf(OwnerConnection &collector)
{
    const PinnedAnswer answer = collector.ask("GET", "/machines");
    if (answer.status != 200)
        return std::nullopt;
    return fromJsonArray<Machine>(
        answer.json().value_or(QJsonObject()).value("machines"_L1).toArray());
}

// The one that `which` names, by its number or its name, or else why not.
std::optional<Machine> machineNamed(const QList<Machine> &machines, const QString &which,
                                    QString &why)
{
    QList<Machine> meant;
    std::copy_if(machines.begin(), machines.end(), std::back_inserter(meant),
                 [&which](const Machine &machine) {
                     return machine.name == which || QString::number(machine.id) == which;
                 });
    if (meant.isEmpty()) {
        why = u"no paired machine is called \"%1\""_s.arg(which);
        return std::nullopt;
    }
    if (meant.size() > 1) {
        why = u"more than one machine is called \"%1\": give its number"_s.arg(which);
        return std::nullopt;
    }
    return meant.first();
}

} // namespace

QStringList pairingCodeLines(const QString &link, std::optional<int> columns)
{
    if (!columns)
        return {};
    const auto place = PairingLink::fromString(link);
    if (!place) {
        return {u"There is no code for a phone or tablet to scan, as the collector knows no "
                "address that one could reach. If it has one, type it there."_s};
    }
    const auto code = QrCode::of(link.toUtf8());
    if (code && code->fullSize() <= *columns) {
        return QStringList{u"The High Raven app of a phone or tablet scans this code instead:"_s} +
               code->terminalLines();
    }
    QStringList addresses;
    for (const QHostAddress &host : place->hosts)
        addresses.append(host.toString());
    return {u"The code for a phone or tablet does not fit into this window. Make it %1 columns "
            "wide and run the command again, or type the address there: %2, port %3"_s
                .arg(code ? code->fullSize() : 0)
                .arg(addresses.join(u" or "_s))
                .arg(place->port)};
}

int pairAMachine(const AppPaths &paths)
{
    return PairingTalk(paths).run();
}

int printMachines(const AppPaths &paths)
{
    OwnerConnection collector(paths);
    const auto machines = machinesOf(collector);
    if (!machines)
        return notAnswered(collector);
    if (machines->isEmpty())
        printLine(u"no machine is paired"_s);
    for (const Machine &machine : *machines) {
        const QString heard =
            isSet(machine.lastHeard)
                ? u"last heard from %1"_s.arg(QDateTime::fromStdTimePoint(machine.lastHeard)
                                                  .toLocalTime()
                                                  .toString(u"yyyy-MM-dd hh:mm"_s))
                : u"never heard from"_s;
        QString secondary = machine.secondary == "allowed"_L1 ? u", a secondary"_s
                            : machine.secondary == "asked"_L1
                                ? u", asks to work as a secondary (machines allow-secondary)"_s
                                : QString();
        if (machine.stepDown == "asked"_L1)
            secondary += u", asks to become the primary in place of this one (step-down)"_s;
        else if (machine.stepDown == "took_place"_L1)
            secondary += u", took the place of this one on %1 (step-down)"_s.arg(
                QDateTime::fromStdTimePoint(machine.tookPlaceAt)
                    .toLocalTime()
                    .toString(u"yyyy-MM-dd"_s));
        const QString which = machine.isLocal    ? u" (this computer)"_s
                              : machine.isViewer ? u" (a viewer)"_s
                                                 : QString();
        printLine(
            u"%1  %2%3, %4%5"_s.arg(machine.id, 3).arg(machine.name, which, heard, secondary));
    }
    return 0;
}

std::optional<MachineChange> machineChangeOf(const QString &word)
{
    if (word == "remove"_L1)
        return MachineChange::Remove;
    if (word == "allow-secondary"_L1)
        return MachineChange::AllowSecondary;
    if (word == "deny-secondary"_L1)
        return MachineChange::DenySecondary;
    return std::nullopt;
}

int changeMachine(const AppPaths &paths, MachineChange change, const QString &which)
{
    OwnerConnection collector(paths);
    const auto machines = machinesOf(collector);
    if (!machines)
        return notAnswered(collector);
    QString why;
    const auto named = machineNamed(*machines, which, why);
    if (!named)
        return failed(why);
    const Machine &machine = *named;
    const QByteArray path = "/machines/" + QByteArray::number(machine.id);
    const bool removes = change == MachineChange::Remove;
    const PinnedAnswer answer =
        removes ? collector.ask("DELETE", path)
                : collector.ask("PUT", path + "/secondary",
                                {{"allow"_L1, change == MachineChange::AllowSecondary}});
    if (answer.status == 0)
        return notAnswered(collector);
    if (answer.status != (removes ? 204 : 200))
        return failed(messageOf(answer));
    switch (change) {
    case MachineChange::Remove:
        printLine(u"\"%1\" is removed, and its tokens do not work any more"_s.arg(machine.name));
        if (!machine.isLocal) {
            printLine(
                u"It had the tokens for GitHub and GitLab: if it is lost, revoke them there"_s);
        }
        break;
    case MachineChange::AllowSecondary:
        printLine(
            u"\"%1\" may work as a secondary: its collector gets a copy of the settings, with "
            "the tokens for GitHub and GitLab"_s.arg(machine.name));
        break;
    case MachineChange::DenySecondary:
        printLine(u"\"%1\" may not work as a secondary: the token of its collector does not work "
                  "any more"_s.arg(machine.name));
        if (machine.secondary == "allowed"_L1) {
            printLine(u"If it is lost or offline, it keeps its copy of the tokens for GitHub and "
                      "GitLab: revoke them there too"_s);
        }
        break;
    }
    return 0;
}

bool isStepDownAnswer(const QString &word)
{
    return word == "secondary"_L1 || word == "off"_L1 || word == "refuse"_L1;
}

int stepDown(const AppPaths &paths, const QString &which, const QString &then)
{
    OwnerConnection collector(paths);
    const auto machines = machinesOf(collector);
    if (!machines)
        return notAnswered(collector);
    QString why;
    const auto machine = machineNamed(*machines, which, why);
    if (!machine)
        return failed(why);
    if (machine->stepDown.isEmpty()) {
        return failed(u"\"%1\" does not ask this collector to step down"_s.arg(machine->name));
    }
    // A collector with no Watcher beside it has no computer that could move, so it can only be
    // turned off.
    const bool hasOwnComputer = std::ranges::any_of(*machines, &Machine::isLocal);
    const QString answer = !then.isEmpty() ? then : hasOwnComputer ? u"secondary"_s : u"off"_s;
    const bool allows = answer != "refuse"_L1;
    QJsonObject body{{"allow"_L1, allows}};
    if (allows)
        body.insert("then"_L1, answer);
    const PinnedAnswer given =
        collector.ask("PUT", "/machines/" + QByteArray::number(machine->id) + "/primary", body);
    if (given.status == 0)
        return notAnswered(collector);
    if (given.status != 200)
        return failed(messageOf(given));
    if (!allows) {
        printLine(u"Refused: \"%1\" stays a secondary of this collector."_s.arg(machine->name));
    } else if (answer == "secondary"_L1) {
        printLine(
            u"This collector has stepped down for the collector of \"%1\", and becomes its "
            "secondary. Its machines are told to move there. The app that runs it starts "
            "it again as a secondary; one that runs by itself, stop it and start it again."_s.arg(
                machine->name));
    } else {
        printLine(u"This collector has stepped down for the collector of \"%1\", and is to be "
                  "turned off. Its machines are told to move there. The app that runs it stops "
                  "it; one that runs by itself, stop it."_s.arg(machine->name));
    }
    return 0;
}

} // namespace highraven
