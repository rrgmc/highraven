// Several days of sessions, as the collector would have logged them, applied in every order in
// which they can arrive. fixtures/replay.jsonl is invented, with the events in the order of their
// time, and fixtures/replay.expected.txt says by hand what must come of them.
//
// A real log can take the place of the invented one, from a file outside the repository, since it
// holds real titles and projects:
//   HIGHRAVEN_REPLAY_LOG   a file of neutral events, one a line, in the order of their arrival
//   HIGHRAVEN_REPLAY_DUMP  a file to write the result to, as JSON, to compare it with something
//   else
#include "TestBoard.h"

#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTest>

#include <algorithm>
#include <random>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{

// When I was told of something depends on when its events arrived. Everything else does not.
NoticeRules noNotices()
{
    NoticeRules rules;
    rules.needsInput = false;
    return rules;
}

QList<Event> readLog(const QString &file)
{
    QFile log(file);
    if (!log.open(QIODevice::ReadOnly))
        qFatal("cannot read %s", qPrintable(file));
    QList<Event> events;
    while (!log.atEnd()) {
        QString error;
        const auto event =
            Event::fromJson(QJsonDocument::fromJson(log.readLine()).object(), &error);
        if (!event)
            qFatal("line %lld: %s", static_cast<long long>(events.size() + 1), qPrintable(error));
        events.append(*event);
    }
    return events;
}

QString clock(Time time)
{
    return timeToText(time).sliced(5, 14).replace(u'T', u' '); // "03-02 09:00:00"
}

QString minutes(const WorkTimes &times)
{
    const auto text = [](qint64 seconds) {
        return u"%1:%2"_s.arg(seconds / 60).arg(seconds % 60, 2, 10, u'0');
    };
    return u"worked %1, waiting %2, idle %3"_s.arg(text(times.worked), text(times.waiting),
                                                   text(times.idle));
}

// Hours with every session that worked at all, or whose summary changed.
HoursCount everySession()
{
    HoursCount count;
    count.least = 0s;
    count.list = HoursCount::List::SummaryOrWorked;
    return count;
}

// What the board tells, as a person would check it.
QString told(TestBoard &board)
{
    QStringList lines{u"Activity"_s};
    QList<Activity> entries = board->activity({}, 10'000).entries;
    std::reverse(entries.begin(), entries.end());
    for (const Activity &entry : std::as_const(entries)) {
        QString line = u"  %1  %2  %3"_s.arg(clock(entry.time), entry.sessionId.section(u':', 1),
                                             toText(entry.kind));
        if (entry.kind == ActivityKind::Summary)
            line += u" \"%1\""_s.arg(entry.summary);
        else if (entry.kind == ActivityKind::State)
            line += u" %1 -> %2"_s.arg(toText(*entry.from), toText(entry.state));
        if (entry.isInferred)
            line += u", guessed"_s;
        if (entry.subagents > 0)
            line += u", %1 subagents"_s.arg(entry.subagents);
        if (entry.background)
            line += u", other work"_s;
        if (!entry.waitPr.isEmpty())
            line += u", waits on CI"_s;
        if (!entry.detail.isEmpty())
            line += u" (%1)"_s.arg(entry.detail);
        lines << line;
    }
    lines << QString() << u"Sessions"_s;
    const QList<Session> sessions = board->sessions(true);
    for (const Session &session : sessions) {
        QString line = u"  %1 \"%2\": %3"_s.arg(session.id.section(u':', 1), session.title,
                                                toText(session.state));
        for (const auto &[is, name] : {std::pair{session.stuck, u"stuck"_s},
                                       {session.stale, u"stale"_s},
                                       {session.archived, u"archived"_s}})
            line += is ? u", "_s + name : QString();
        lines << line << u"    "_s + minutes(session.times);
        const QList<WorkDay> days = board->history(session.id, {}, 1).days;
        for (const WorkDay &day : days)
            lines << u"    %1: %2"_s.arg(day.day, minutes(day.times));
    }
    lines << QString() << u"Hours"_s;
    const HoursDay today = board->hours({});
    for (QDate day = QDate::fromString(today.firstDay, Qt::ISODate);
         day <= QDate::fromString(today.today, Qt::ISODate); day = day.addDays(1)) {
        QList<Hour> hours = board->hours(day, {}, everySession()).hours;
        std::reverse(hours.begin(), hours.end());
        for (const Hour &hour : std::as_const(hours)) {
            lines << u"  %1: worked %2 min, %3 need input, %4 stuck, %5 ended"_s
                         .arg(clock(hour.start).first(11))
                         .arg(hour.workedSeconds / 60)
                         .arg(hour.needsInput)
                         .arg(hour.stuck)
                         .arg(hour.ended);
            for (const DigestLine &line : hour.lines) {
                lines << u"    %1, %2: %3 (%4)"_s.arg(line.machine, line.project, line.summary,
                                                      toText(line.state));
            }
        }
    }
    return lines.join(u'\n') + u'\n';
}

// All of it, for comparing: an equal text is an equal board.
QByteArray everything(TestBoard &board)
{
    QJsonArray sessions;
    const QList<Session> all = board->sessions(true);
    for (const Session &session : all) {
        sessions.append(QJsonObject{
            {"session"_L1, session.toJson()},
            {"history"_L1, board->history(session.id, {}, 100'000).toJson()},
        });
    }
    QJsonArray days;
    const HoursDay today = board->hours({});
    for (QDate day = QDate::fromString(today.firstDay, Qt::ISODate);
         day <= QDate::fromString(today.today, Qt::ISODate); day = day.addDays(1))
        days.append(board->hours(day, {}, everySession()).toJson());
    return QJsonDocument(QJsonObject{{"sessions"_L1, sessions},
                                     {"activity"_L1, board->activity({}, 1'000'000).toJson()},
                                     {"days"_L1, days}})
        .toJson();
}

// An event on its way to the collector.
struct Delivery {
    Time arrival;
    Event event;
};

} // namespace

class ReplayTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void tellsWhatIsExpected();
    void anyOrderIsTheSame_data();
    void anyOrderIsTheSame();
    void twiceIsTheSame();
    void survivesRestarts();

private:
    // Lets the events arrive at their times, with the clocks running, and settles at m_now.
    QByteArray replay(QList<Delivery> deliveries, int restartEvery = 0) const;
    QByteArray settled(TestBoard &board) const;
    QList<Delivery> onTime() const;

    bool m_isReal = false;
    QList<Event> m_log;
    Time m_now;
    QByteArray m_expected;
};

void ReplayTest::initTestCase()
{
    const QString real = qEnvironmentVariable("HIGHRAVEN_REPLAY_LOG");
    m_isReal = !real.isEmpty();
    m_log = readLog(m_isReal ? real : QStringLiteral(HIGHRAVEN_REPLAY_FIXTURES "/replay.jsonl"));
    QVERIFY(!m_log.isEmpty());
    const auto newest = std::max_element(
        m_log.begin(), m_log.end(), [](const Event &a, const Event &b) { return a.time < b.time; });
    // Soon after the last event, so that a session can still be at work.
    m_now = m_isReal ? newest->time + 1s : timeFromText(u"2026-03-05T09:30:00Z");
    m_expected = replay(onTime());

    const QString dump = qEnvironmentVariable("HIGHRAVEN_REPLAY_DUMP");
    if (!dump.isEmpty()) {
        QFile file(dump);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(m_expected);
    }
}

QList<Delivery> ReplayTest::onTime() const
{
    QList<Delivery> deliveries;
    for (const Event &event : m_log)
        deliveries.append({event.time, event});
    return deliveries;
}

QByteArray ReplayTest::settled(TestBoard &board) const
{
    board.setTime(m_now);
    board->tick();
    return everything(board);
}

QByteArray ReplayTest::replay(QList<Delivery> deliveries, int restartEvery) const
{
    std::stable_sort(deliveries.begin(), deliveries.end(),
                     [](const Delivery &a, const Delivery &b) { return a.arrival < b.arrival; });
    TestBoard board({}, QTimeZone::UTC, noNotices());
    int count = 0;
    for (const Delivery &delivery : std::as_const(deliveries)) {
        board.setTime(std::min(delivery.arrival, m_now));
        board->tick();
        board->apply({delivery.event});
        if (restartEvery > 0 && ++count % restartEvery == 0)
            board.reopen();
    }
    return settled(board);
}

void ReplayTest::tellsWhatIsExpected()
{
    if (m_isReal)
        QSKIP("a real log is compared by hand");
    TestBoard board({}, QTimeZone::UTC, noNotices());
    board->apply(m_log); // as one batch, which is one more way to arrive
    QCOMPARE(settled(board), m_expected);
    QFile file(QStringLiteral(HIGHRAVEN_REPLAY_FIXTURES "/replay.expected.txt"));
    QVERIFY(file.open(QIODevice::ReadOnly | QIODevice::Text));
    const QStringList expected = QString::fromUtf8(file.readAll()).split(u'\n');
    const QStringList got = told(board).split(u'\n');
    for (qsizetype i = 0; i < qMin(got.size(), expected.size()); ++i)
        QCOMPARE(got.at(i), expected.at(i));
    QCOMPARE(got.size(), expected.size());
}

void ReplayTest::anyOrderIsTheSame_data()
{
    QTest::addColumn<int>("seed");
    QTest::addColumn<int>("lateMinutes"); // at most; -1 is any order at all
    for (int seed = 1; seed <= (m_isReal ? 2 : 10); ++seed) {
        QTest::addRow("seconds late, %d", seed) << seed << 1;
        QTest::addRow("hours late, %d", seed) << seed << 5 * 60;
        QTest::addRow("any order, %d", seed) << seed << -1;
    }
}

void ReplayTest::anyOrderIsTheSame()
{
    QFETCH(const int, seed);
    QFETCH(const int, lateMinutes);
    std::mt19937 random(static_cast<unsigned>(seed));
    QList<Delivery> deliveries = onTime();
    if (lateMinutes < 0) {
        std::shuffle(deliveries.begin(), deliveries.end(), random);
        for (Delivery &delivery : deliveries)
            delivery.arrival = m_now;
    } else {
        // Most come at once. The others wait in a queue, and each machine's network has its moods.
        for (Delivery &delivery : deliveries) {
            if (random() % 3 == 0)
                delivery.arrival +=
                    std::chrono::seconds(random() % (static_cast<unsigned>(lateMinutes) * 60));
        }
    }
    const QByteArray got = replay(deliveries);
    QVERIFY2(got == m_expected, "the board is another one");
}

void ReplayTest::twiceIsTheSame()
{
    std::mt19937 random(7);
    QList<Delivery> deliveries = onTime();
    const QList<Delivery> again = deliveries;
    for (const Delivery &delivery : again) {
        // The answer was lost, so the queue sends it again: at once, or after a day.
        deliveries.append({delivery.arrival + (random() % 2 == 0 ? 0h : 24h), delivery.event});
    }
    const QByteArray got = replay(deliveries);
    QVERIFY2(got == m_expected, "the board is another one");
}

void ReplayTest::survivesRestarts()
{
    const int every = m_isReal ? 1000 : 5;
    const QByteArray got = replay(onTime(), every);
    QVERIFY2(got == m_expected, "the board is another one");
    if (!m_isReal)
        return;
    TestBoard board({}, QTimeZone::UTC, noNotices());
    board->apply(m_log);
    QElapsedTimer taken;
    taken.start();
    board.reopen();
    qInfo("a start with %lld events took %lld ms", static_cast<long long>(m_log.size()),
          static_cast<long long>(taken.elapsed()));
}

QTEST_GUILESS_MAIN(ReplayTest)
#include "tst_replay.moc"
