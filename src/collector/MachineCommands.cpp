#include "collector/MachineCommands.h"

#include "collector/OwnerConnection.h"
#include "platform/core/Console.h"
#include "platform/core/LineReader.h"
#include "protocol/Json.h"
#include "protocol/Machine.h"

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
                  "collector\" in Reporter's menu or in High Raven, or run: highraven-reporter "
                  "pair"_s);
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
        if (request.id != m_shown.id) {
            if (!m_shown.id.isEmpty() && request.id.isEmpty() && state.isOpen)
                printLine(u"\"%1\" has left."_s.arg(m_shown.machine));
            m_shown = request;
            if (!request.id.isEmpty()) {
                m_machine = request.machine;
                printLine(u"\"%1\" wants to connect. Its number must be: %2"_s.arg(request.machine,
                                                                                   request.number));
                printLine(u"Does it show the same number? (y/n)"_s);
                m_input.ask();
            }
        }
        if (state.isOpen || !request.id.isEmpty())
            return;
        if (state.whyClosed == "paired"_L1) {
            printLine(u"\"%1\" is paired."_s.arg(m_machine));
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
        // Between two looks: each waits for its answer.
        if (m_isAsking) {
            QTimer::singleShot(50ms, this, [this, line] { takeLine(line); });
            return;
        }
        m_isAsking = true;
        const PinnedAnswer given =
            m_collector.ask("PUT", "/pairing/" + m_shown.id.toUtf8(), {{"allow"_L1, isYes}});
        m_isAsking = false;
        if (given.status == 0) {
            end(notAnswered(m_collector));
        } else if (given.status != 200) {
            printLine(u"That request is over."_s);
        } else if (isYes) {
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
    QString m_machine;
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

} // namespace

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
        printLine(
            u"%1  %2%3, %4"_s.arg(machine.id, 3)
                .arg(machine.name, machine.isLocal ? u" (this computer)"_s : QString(), heard));
    }
    return 0;
}

int removeMachine(const AppPaths &paths, const QString &which)
{
    OwnerConnection collector(paths);
    const auto machines = machinesOf(collector);
    if (!machines)
        return notAnswered(collector);
    QList<Machine> meant;
    std::copy_if(machines->begin(), machines->end(), std::back_inserter(meant),
                 [&which](const Machine &machine) {
                     return machine.name == which || QString::number(machine.id) == which;
                 });
    if (meant.isEmpty())
        return failed(u"no paired machine is called \"%1\""_s.arg(which));
    if (meant.size() > 1)
        return failed(u"more than one machine is called \"%1\": give its number"_s.arg(which));
    const PinnedAnswer answer =
        collector.ask("DELETE", "/machines/" + QByteArray::number(meant.first().id));
    if (answer.status == 0)
        return notAnswered(collector);
    if (answer.status != 204)
        return failed(messageOf(answer));
    printLine(u"\"%1\" is removed, and its tokens do not work any more"_s.arg(meant.first().name));
    return 0;
}

} // namespace highraven
