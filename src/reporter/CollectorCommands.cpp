#include "reporter/CollectorCommands.h"

#include "paired/CollectorPairer.h"
#include "paired/CollectorWatch.h"
#include "platform/core/AppPaths.h"
#include "platform/core/Console.h"
#include "platform/core/LineReader.h"

#include <QEventLoop>

#include <algorithm>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

const char kCollectorsUsage[] = "collectors [first <which>|address <which> [address...]|"
                                "remove <which>], where <which> is a number or a name of the list";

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

int printCollectors(const AppPaths &paths)
{
    CollectorWatch watch(paths, TokenKind::Reporter);
    QString error;
    if (!watch.start(&error))
        return failed(error);
    if (watch.links().empty()) {
        printLine(u"no collector is paired"_s);
        return 0;
    }
    // For all of them together.
    QEventLoop loop;
    QObject::connect(&watch, &CollectorWatch::stateChanged, &loop, [&] {
        const bool isLooking = std::ranges::any_of(watch.links(), [](const auto &link) {
            return link->state() == CollectorLink::State::Looking;
        });
        if (!isLooking)
            loop.quit();
    });
    QTimer::singleShot(10s, &loop, &QEventLoop::quit);
    loop.exec();
    int number = 0;
    for (const auto &link : watch.links()) {
        printLine(u"%1  %2%3 at %4: %5"_s.arg(
            QString::number(++number).rightJustified(3), link->name(),
            link->collector().isLocal ? u" (this computer)"_s : QString(),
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

int forget(const AppPaths &paths, const KnownCollector &collector)
{
    CollectorWatch watch(paths, TokenKind::Reporter);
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

std::optional<int> runCollectorsCommand(const AppPaths &paths, const QStringList &arguments)
{
    if (arguments.isEmpty())
        return printCollectors(paths);
    const QString what = arguments.first();
    const qsizetype count = arguments.size();
    if (!((what == "first"_L1 || what == "remove"_L1) && count == 2) &&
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
            if (what == "first"_L1)
                std::rotate(all.collectors.begin(), it, it + 1);
            else
                it->byHand = places;
        },
        &error);
    if (!done)
        return failed(error);
    if (what == "first"_L1)
        printLine(u"\"%1\" is the preferred collector now"_s.arg(collector->name));
    else if (places.isEmpty())
        printLine(
            u"\"%1\" is only looked for by discovery and where it was last"_s.arg(collector->name));
    else
        printLine(u"\"%1\" is also looked for there"_s.arg(collector->name));
    return 0;
}

} // namespace highraven
