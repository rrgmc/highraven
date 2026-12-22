#include "watcher/CollectorCommands.h"

#include "paired/CollectorPairer.h"
#include "paired/CollectorWatch.h"
#include "platform/channel/ProgramChannel.h"
#include "platform/core/AppPaths.h"
#include "platform/core/Console.h"
#include "platform/core/LineReader.h"

#include <QEventLoop>
#include <QJsonArray>

#include <algorithm>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

const char kCollectorsUsage[] =
    "collectors [main <which>|use <which>|address <which> "
    "[address...]|remove <which>], where <which> is a number or a name of the list";

namespace
{

int failed(const QString &why)
{
    printErrorLine(why);
    return 1;
}

// The user at the machine, from the search to "paired".
class ConnectTalk : public QObject
{
public:
    explicit ConnectTalk(const AppPaths &paths) : m_pairer(paths)
    {
        connect(&m_pairer, &CollectorPairer::found, this, &ConnectTalk::showFound);
        connect(&m_pairer, &CollectorPairer::numberReady, this, &ConnectTalk::showNumber);
        connect(&m_pairer, &CollectorPairer::allowed, this, [this] {
            if (!m_isConfirmed)
                printLine(u"Allowed there. Now it needs your answer here."_s);
        });
        connect(&m_pairer, &CollectorPairer::paired, this, [this](const KnownCollector &collector) {
            printLine(u"Paired with \"%1\"."_s.arg(collector.name));
            end(0);
        });
        connect(&m_pairer, &CollectorPairer::failed, this,
                [this](const QString &why) { end(failed(why)); });
        connect(&m_input, &LineReader::line, this, &ConnectTalk::takeLine);
        connect(&m_input, &LineReader::ended, this, [this] {
            if (m_isConfirmed)
                return; // it has said all that was asked
            m_pairer.cancel();
            end(failed(u"Cancelled."_s));
        });
    }

    int run(const QString &address)
    {
        if (address.isEmpty())
            seek();
        else if (!m_pairer.connectTo(address))
            return failed(
                u"\"%1\" is not an address, such as 192.0.2.7 or 192.0.2.7:47611"_s.arg(address));
        if (!m_code)
            m_loop.exec();
        // What it says last is on its way to the collector.
        QEventLoop goodbye;
        QTimer::singleShot(200ms, &goodbye, &QEventLoop::quit);
        goodbye.exec();
        return *m_code;
    }

private:
    void seek()
    {
        printLine(u"Looking for collectors..."_s);
        m_pairer.seek();
    }

    void showFound(const QList<CollectorPairer::Candidate> &candidates, const QString &error)
    {
        m_candidates = candidates;
        if (!error.isEmpty())
            printLine(u"Cannot look for collectors: %1"_s.arg(error));
        else if (candidates.isEmpty())
            printLine(u"None answered. A firewall or another network may be in between."_s);
        int number = 0;
        for (const CollectorPairer::Candidate &one : candidates) {
            QString state = one.isOpen ? u"open for pairing"_s : u"not open for pairing"_s;
            if (one.isPaired)
                state += u", paired already"_s;
            if (!one.secondaryOf.isEmpty())
                state += u", a secondary of %1"_s.arg(one.secondaryOf);
            printLine(u"%1  %2 at %3 (%4)"_s.arg(QString::number(++number).rightJustified(3),
                                                 one.name, one.places.first().toString(), state));
        }
        printLine(candidates.isEmpty()
                      ? u"Type its address, or press Enter to look again:"_s
                      : u"Type its number or an address, or press Enter to look again:"_s);
        m_isChoosing = true;
        m_input.ask();
    }

    void showNumber(const QString &number, const QString &collectorName)
    {
        printLine(u"\"%1\" must show this number: %2"_s.arg(collectorName, number));
        printLine(u"Does it show the same number? (y/n)"_s);
        m_input.ask();
    }

    void takeLine(const QString &line)
    {
        if (m_isChoosing) {
            m_isChoosing = false;
            choose(line);
            return;
        }
        const QString answer = line.toLower();
        if (answer == "y"_L1 || answer == "yes"_L1) {
            m_isConfirmed = true;
            printLine(u"Waiting for the answer on the collector's side."_s);
            m_pairer.confirm();
        } else if (answer == "n"_L1 || answer == "no"_L1) {
            m_pairer.cancel();
            end(failed(u"Not paired. If the numbers differ, somebody else may have answered."_s));
        } else {
            printLine(u"Please answer y or n."_s);
            m_input.ask();
        }
    }

    void choose(const QString &line)
    {
        if (line.isEmpty()) {
            seek();
            return;
        }
        bool isNumber = false;
        const int number = line.toInt(&isNumber);
        if (isNumber && number >= 1 && number <= m_candidates.size()) {
            m_pairer.connectTo(m_candidates.at(number - 1));
            return;
        }
        if (!isNumber && m_pairer.connectTo(line))
            return;
        printLine(u"That is neither a number of the list nor an address. Again:"_s);
        m_isChoosing = true;
        m_input.ask();
    }

    void end(int code)
    {
        if (!m_code)
            m_code = code;
        m_loop.quit();
    }

    CollectorPairer m_pairer;
    LineReader m_input;
    QEventLoop m_loop;
    QList<CollectorPairer::Candidate> m_candidates;
    std::optional<int> m_code;
    bool m_isChoosing = false;
    bool m_isConfirmed = false;
};

QString wordsFor(const CollectorLink &link)
{
    switch (link.state()) {
    case CollectorLink::State::Looking:
        return u"no answer yet"_s;
    case CollectorLink::State::Answering:
        return u"answers"_s;
    default:
        return link.error();
    }
}

// Until it is known of each whether it answers, for all of them together.
void waitForAll(const CollectorWatch &watch)
{
    const auto isLooking = [&watch] {
        return std::ranges::any_of(watch.links(), [](const auto &link) {
            return link->state() == CollectorLink::State::Looking;
        });
    };
    if (!isLooking())
        return;
    QEventLoop loop;
    QObject::connect(&watch, &CollectorWatch::stateChanged, &loop, [&] {
        if (!isLooking())
            loop.quit();
    });
    QTimer::singleShot(10s, &loop, &QEventLoop::quit);
    loop.exec();
}

int printCollectors(const AppPaths &paths)
{
    CollectorWatch watch(paths, TokenKind::Watcher);
    QString error;
    if (!watch.start(&error))
        return failed(error);
    if (watch.links().empty()) {
        printLine(u"no collector is paired"_s);
        return 0;
    }
    waitForAll(watch);
    int number = 0;
    for (const auto &link : watch.links()) {
        QStringList notes;
        if (link.get() == watch.main())
            notes << u"main"_s;
        else if (link.get() == watch.current())
            notes << u"used meanwhile"_s;
        if (link->collector().isLocal)
            notes << u"this computer"_s;
        printLine(u"%1  %2%3 at %4: %5"_s.arg(
            QString::number(++number).rightJustified(3), link->name(),
            notes.isEmpty() ? QString() : u" (%1)"_s.arg(notes.join(u", "_s)),
            link->place() ? link->place()->toString() : u"an unknown address"_s, wordsFor(*link)));
        QStringList byHand;
        for (const HostPort &place : link->collector().byHand)
            byHand.append(place.toString());
        if (!byHand.isEmpty())
            printLine(u"       also looked for at: "_s + byHand.join(u", "_s));
    }
    return 0;
}

// The one that the user means by its number or its name.
const KnownCollector *meant(const PairedList::Content &list, const QString &which, QString *error)
{
    const KnownCollector *found = nullptr;
    for (qsizetype i = 0; i < list.collectors.size(); ++i) {
        const KnownCollector &one = list.collectors.at(i);
        if (QString::number(i + 1) != which && one.name != which)
            continue;
        if (found) {
            *error = u"more than one collector is called \"%1\": give its number"_s.arg(which);
            return nullptr;
        }
        found = &one;
    }
    if (!found)
        *error = u"no paired collector is called \"%1\""_s.arg(which);
    return found;
}

// The user's yes to another collector while the main one is away.
int use(const AppPaths &paths, const KnownCollector &collector)
{
    CollectorWatch watch(paths, TokenKind::Watcher);
    QString error;
    if (!watch.start(&error))
        return failed(error);
    const CollectorLink *main = watch.main();
    if (!main || main->id() == collector.id) {
        if (!watch.useMain(&error))
            return failed(error);
        printLine(u"\"%1\", the main collector, is the only one used now"_s.arg(collector.name));
        return 0;
    }
    waitForAll(watch);
    if (main->isAnswering())
        return failed(
            u"\"%1\", the main collector, answers: another one is only used while it does "
            "not"_s.arg(main->name()));
    if (!watch.useInstead(collector.id, &error))
        return failed(error);
    printLine(u"\"%1\" is used until \"%2\" is back"_s.arg(collector.name, main->name()));
    return 0;
}

int forget(const AppPaths &paths, const KnownCollector &collector)
{
    CollectorWatch watch(paths, TokenKind::Watcher);
    QEventLoop loop;
    bool wasTold = false;
    QObject::connect(&watch, &CollectorWatch::forgotten, &loop, [&](const QString &, bool told) {
        wasTold = told;
        loop.quit();
    });
    QString error;
    if (!watch.start(&error) || !watch.forget(collector.id, &error))
        return failed(error);
    loop.exec(); // the request has a limit
    printLine(u"\"%1\" is off the list, and gets no more events"_s.arg(collector.name));
    if (!wasTold)
        printLine(
            u"It did not answer, so this computer is still on its list: remove it there too"_s);
    return 0;
}

} // namespace

int pairWithACollector(const AppPaths &paths, const QString &address)
{
    return ConnectTalk(paths).run(address);
}

int moveToACollector(const AppPaths &paths, const QString &address)
{
    QJsonObject request{{"do"_L1, "moves"_L1}};
    if (!address.isEmpty())
        request.insert("address"_L1, address);
    const auto answer = askProgram(paths, App::Watcher, request, 30s);
    if (!answer)
        return failed(u"the collector does not run: start it first, with `start`"_s);
    if (!answer->value("ok"_L1).toBool())
        return failed(answer->value("error"_L1).toString());
    const QJsonObject moves = answer->value("moves"_L1).toObject();
    const QJsonArray offers = moves.value("offers"_L1).toArray();
    if (offers.isEmpty()) {
        const QString error = moves.value("error"_L1).toString();
        printLine(error.isEmpty() ? u"No collector has taken the place of one that this computer "
                                    "is paired with, as far as can be seen now."_s
                                  : error);
        return 0;
    }
    LineReader input;
    int code = 0;
    for (const QJsonValue &offer : offers) {
        const QString from = offer["from"_L1].toString();
        const QString to = offer["to"_L1].toString();
        printLine(
            u"%1 is the new primary, in place of %2. Use it from now on? (y/n)"_s.arg(to, from));
        const QJsonArray others = offer["others"_L1].toArray();
        for (const QJsonValue &other : others) {
            printLine(u"  %1 says so too, but took its place later: this one is the first"_s.arg(
                other["to"_L1].toString()));
        }
        QString line;
        bool hasEnded = false;
        while (true) {
            QEventLoop loop;
            QObject::connect(&input, &LineReader::line, &loop, [&](const QString &text) {
                line = text.toLower();
                loop.quit();
            });
            QObject::connect(&input, &LineReader::ended, &loop, [&] {
                hasEnded = true;
                loop.quit();
            });
            input.ask();
            loop.exec();
            if (hasEnded || line == "y"_L1 || line == "yes"_L1 || line == "n"_L1 || line == "no"_L1)
                break;
            printLine(u"Please answer y or n."_s);
        }
        if (hasEnded || line.startsWith(u'n')) {
            printLine(u"This computer stays with %1 for now."_s.arg(from));
            continue;
        }
        const auto moved = askProgram(paths, App::Watcher,
                                      {{"do"_L1, "move"_L1},
                                       {"from"_L1, offer["from_fingerprint"_L1]},
                                       {"to"_L1, offer["to_fingerprint"_L1]}},
                                      70s);
        if (moved && moved->value("ok"_L1).toBool()) {
            printLine(u"This computer uses %1 now, in place of %2."_s.arg(to, from));
        } else {
            code = failed(moved ? moved->value("error"_L1).toString()
                                : u"the collector did not answer"_s);
        }
    }
    return code;
}

std::optional<int> runCollectorsCommand(const AppPaths &paths, const QStringList &arguments)
{
    if (arguments.isEmpty())
        return printCollectors(paths);
    const QString what = arguments.first();
    const qsizetype count = arguments.size();
    if (!((what == "main"_L1 || what == "use"_L1 || what == "remove"_L1) && count == 2) &&
        !(what == "address"_L1 && count >= 2))
        return std::nullopt;

    const PairedList list(paths);
    QString error;
    const auto content = list.load(&error);
    if (!content)
        return failed(error);
    const KnownCollector *collector = meant(*content, arguments.at(1), &error);
    if (!collector)
        return failed(error);
    if (what == "remove"_L1)
        return forget(paths, *collector);
    if (what == "use"_L1)
        return use(paths, *collector);

    QList<HostPort> places;
    const QStringList texts = arguments.sliced(2);
    for (const QString &text : texts) {
        const auto place = HostPort::parse(text, paths.ports().collector);
        if (!place)
            return failed(u"\"%1\" is not an address"_s.arg(text));
        places.append(*place);
    }
    const bool done = list.change(
        [&](PairedList::Content &all) {
            const auto it = std::ranges::find(all.collectors, collector->id, &KnownCollector::id);
            if (it == all.collectors.end())
                return;
            if (what == "main"_L1)
                all.makeMain(collector->id);
            else
                it->byHand = places;
        },
        &error);
    if (!done)
        return failed(error);
    if (what == "main"_L1)
        printLine(u"\"%1\" is the main collector now"_s.arg(collector->name));
    else if (places.isEmpty())
        printLine(
            u"\"%1\" is only looked for by discovery and where it was last"_s.arg(collector->name));
    else
        printLine(u"\"%1\" is also looked for there"_s.arg(collector->name));
    return 0;
}

} // namespace highraven
