// The cases that the phone apps share (tests/cases/README.md): the filter, the groups and the
// order of a view of the sessions, the lines of the activity, the search, the times that go on, the
// hours of a day, the account usage, and the short texts.
#include "protocol/ForgeTrouble.h"
#include "protocol/Json.h"
#include "protocol/NoticeText.h"
#include "support/SharedCases.h"
#include "support/TimeZoneOf.h"
#include "ui/data/ActivityModel.h"
#include "ui/data/HoursModel.h"
#include "ui/data/OldProjects.h"
#include "ui/data/OldSettings.h"
#include "ui/data/PanelSettings.h"
#include "ui/data/SessionListModel.h"
#include "ui/data/Subagents.h"
#include "ui/data/Texts.h"
#include "ui/data/TimelineModel.h"
#include "ui/data/UsageModel.h"

#include <QTest>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;

namespace
{

// The rows from `next` on that are in `depth` groups or more, each group with what is in it.
QJsonArray listOf(const std::vector<SessionRow> &rows, size_t &next, int depth)
{
    QJsonArray list;
    while (next < rows.size() && rows[next].depth >= depth) {
        const SessionRow &row = rows[next++];
        if (!row.isGroup) {
            list.append(row.key);
            continue;
        }
        QJsonObject group{{"group"_L1, toText(row.level)},
                          {"value"_L1, row.value},
                          {"label"_L1, row.label},
                          {"path"_L1, row.path},
                          {"count"_L1, row.count}};
        put(group, "needs_input"_L1, qint64(row.needsInput));
        put(group, "stuck"_L1, qint64(row.stuck));
        put(group, "pinned"_L1, row.isPinned);
        const QJsonArray inside = listOf(rows, next, depth + 1);
        if (row.isCollapsed)
            group.insert("collapsed"_L1, true);
        else if (!inside.isEmpty()) // the innermost ones of the counts have none
            group.insert("list"_L1, inside);
        list.append(group);
    }
    return list;
}

QHash<QString, SessionPointer> sessionsOf(const QJsonArray &given)
{
    QHash<QString, SessionPointer> sessions;
    for (const auto &value : given) {
        const Session session = Session::fromJson(value.toObject());
        sessions.insert(session.id, std::make_shared<const KnownSession>(KnownSession{session}));
    }
    return sessions;
}

QJsonObject toJson(const HourRow &row)
{
    if (row.isHeading) {
        QJsonObject hour{{"start"_L1, timeToText(row.start)},
                         {"end"_L1, timeToText(row.end)},
                         {"counted_seconds"_L1, row.countedSeconds},
                         {"sessions"_L1, QJsonArray()}};
        put(hour, "current"_L1, row.isCurrent);
        put(hour, "needs_input"_L1, qint64(row.needsInput));
        put(hour, "stuck"_L1, qint64(row.stuck));
        put(hour, "ended"_L1, qint64(row.ended));
        return hour;
    }
    QJsonObject session{{"session"_L1, row.sessionId}, {"counted_seconds"_L1, row.countedSeconds}};
    put(session, "title"_L1, row.title);
    put(session, "project"_L1, row.project);
    put(session, "machine"_L1, row.machine);
    put(session, "summary"_L1, row.summary);
    if (row.state)
        session.insert("state"_L1, toText(*row.state));
    put(session, "stuck"_L1, row.isStuck);
    row.times.writeTo(session);
    return session;
}

QJsonObject told(const Spell &spell)
{
    static const QHash<Spent, QString> names{{Spent::Working, u"working"_s},
                                             {Spent::Waiting, u"waiting"_s},
                                             {Spent::Idle, u"idle"_s},
                                             {Spent::Away, u"away"_s}};
    QJsonObject json{{"spent"_L1, names.value(spell.spent)}, {"from"_L1, timeToText(spell.from)}};
    put(json, "to"_L1, spell.to);
    return json;
}

QJsonObject told(const TimelineLine &line)
{
    using Kind = TimelineLine::Kind;
    static const QHash<Kind, QString> names{
        {Kind::Summary, u"summary"_s}, {Kind::Failure, u"failure"_s}, {Kind::Steps, u"steps"_s},
        {Kind::Pull, u"pull"_s},       {Kind::Tag, u"tag"_s},         {Kind::Need, u"need"_s},
        {Kind::Notice, u"notice"_s},   {Kind::Compact, u"compact"_s}, {Kind::More, u"more"_s}};
    QJsonObject json{{"kind"_L1, names.value(line.kind)}, {"text"_L1, line.text}};
    put(json, "link"_L1, line.link.toString());
    return json;
}

QJsonObject told(const TimelineRow &row, Time now)
{
    switch (row.kind) {
    case TimelineRow::Kind::Day: {
        QJsonArray spells;
        for (const Spell &spell : row.spells)
            spells.append(told(spell));
        QJsonObject json{{"day"_L1, row.day.toString(Qt::ISODate)}, {"spells"_L1, spells}};
        if (row.isPartial)
            json.insert("partial"_L1, true);
        else
            json.insert("text"_L1, texts::turnsOfDay(row.turns, row.waits));
        return json;
    }
    case TimelineRow::Kind::Turn: {
        QJsonArray lines;
        for (const TimelineLine &line : row.lines)
            lines.append(told(line));
        QJsonObject json{{"turn"_L1, row.turn.entries.front().cursor},
                         {"text"_L1, texts::turn(row.turn, now)},
                         {"lines"_L1, lines}};
        put(json, "waited"_L1, texts::waited(row.turn));
        put(json, "open"_L1, row.isOpen);
        return json;
    }
    case TimelineRow::Kind::Entry: {
        QJsonObject json{{"entry"_L1, row.entry.cursor}};
        if (row.seconds >= 0)
            json.insert("seconds"_L1, row.seconds);
        return json;
    }
    case TimelineRow::Kind::Idle:
        return {{"idle"_L1, texts::idleFor(row.seconds)}};
    case TimelineRow::Kind::Look:
        return {{"look"_L1, texts::lookedHere()}};
    case TimelineRow::Kind::Moment:
        break;
    }
    return {{"moment"_L1, row.entry.cursor}, {"text"_L1, texts::activity(row.entry)}};
}

} // namespace

class ViewCasesTest : public QObject
{
    Q_OBJECT

private slots:
    void filtersGroupsAndOrders_data();
    void filtersGroupsAndOrders();
    void levelsOfAttention_data();
    void levelsOfAttention() { filtersGroupsAndOrders(); }
    void countsGroups_data();
    void countsGroups();
    void foldsTheFeed_data();
    void foldsTheFeed();
    void readsTurns_data();
    void readsTurns();
    void leavesOutOldProjects_data();
    void leavesOutOldProjects();
    void searches_data();
    void searches();
    void searchesNotes_data();
    void searchesNotes() { searches(); }
    void countsOn_data();
    void countsOn();
    void readsOldSettings_data();
    void readsOldSettings();
    void asksForHours_data();
    void asksForHours();
    void listsHours_data();
    void listsHours();
    void showsUsage_data();
    void showsUsage();
    void listsSubagents_data();
    void listsSubagents();
    void writesShortTexts_data();
    void writesShortTexts();
    void writesOfAttention_data();
    void writesOfAttention();
};

void ViewCasesTest::filtersGroupsAndOrders_data()
{
    addSharedCases(u"view.json"_s, {u"now"_s, u"sessions"_s, u"settings"_s},
                   {u"categories"_s, u"looks"_s});
}

void ViewCasesTest::filtersGroupsAndOrders()
{
    const QJsonObject input = caseInput();
    const Time now = timeFromText(input.value("now"_L1).toString());
    QVERIFY(isSet(now));
    const QJsonArray given = input.value("sessions"_L1).toArray();
    const QHash<QString, SessionPointer> sessions = sessionsOf(given);
    QVERIFY2(sessions.size() == given.size() && !sessions.contains({}), "each needs an ID");
    const Categories categories =
        Categories::fromJson({{"categories"_L1, input.value("categories"_L1).toArray()}});
    const SessionRows shown = rowsOf(
        sessions, categories, SessionListSettings::fromJson(input.value("settings"_L1).toObject()),
        SessionSearch(), now, {},
        AttentionChoices::fromJson(input.value("attention"_L1).toObject()),
        PillLooks::fromJson(input.value("looks"_L1).toArray()));
    size_t next = 0;
    COMPARE_WITH_CASE((QJsonObject{{"count"_L1, shown.sessionCount},
                                   {"needs_input"_L1, shown.needsInputCount},
                                   {"list"_L1, listOf(shown.rows, next, 0)}}));
}

void ViewCasesTest::levelsOfAttention_data()
{
    addSharedCases(u"attention/view.json"_s, {u"now"_s, u"sessions"_s, u"settings"_s},
                   {u"attention"_s});
}

void ViewCasesTest::countsGroups_data()
{
    addSharedCases(u"counts.json"_s, {u"now"_s, u"sessions"_s, u"settings"_s});
}

void ViewCasesTest::countsGroups()
{
    const QJsonObject input = caseInput();
    const Time now = timeFromText(input.value("now"_L1).toString());
    QVERIFY(isSet(now));
    const auto settings = SessionCountsSettings::fromJson(input.value("settings"_L1).toObject());
    const QHash<QString, SessionPointer> sessions =
        sessionsOf(input.value("sessions"_L1).toArray());
    const auto groupedBy = [&](const QList<GroupLevel> &group) {
        return groupsOf(sessions, {},
                        {settings.filter, settings.usesDashboardFilter, settings.archived,
                         settings.onlyArchived},
                        group, SessionSearch(), now, {}, {});
    };
    const SessionRows shown = groupedBy(settings.group);
    QJsonArray columns;
    if (settings.group.size() > 1) {
        const SessionRows innermost = groupedBy({settings.group.last()});
        for (const SessionRow &row : innermost.rows)
            columns.append(row.value);
    }
    size_t next = 0;
    COMPARE_WITH_CASE((QJsonObject{{"view"_L1, toText(settings.view)},
                                   {"centered"_L1, settings.centered},
                                   {"count"_L1, shown.sessionCount},
                                   {"needs_input"_L1, shown.needsInputCount},
                                   {"groups"_L1, listOf(shown.rows, next, 0)},
                                   {"columns"_L1, columns}}));
}

void ViewCasesTest::foldsTheFeed_data()
{
    addSharedCases(u"feed.json"_s, {u"entries"_s, u"utc_offset"_s});
}

void ViewCasesTest::foldsTheFeed()
{
    const QJsonObject input = caseInput();
    QList<Activity> entries;
    const QJsonArray given = input.value("entries"_L1).toArray();
    for (const auto &value : given)
        entries.append(Activity::fromJson(value.toObject()));
    const TimeZoneOf here(input.value("utc_offset"_L1).toString());
    QJsonArray lines;
    const std::vector<ActivityRow> rows = feedRows(entries);
    for (const ActivityRow &row : rows) {
        if (row.isDay()) {
            lines.append(QJsonObject{{"day"_L1, row.day.toString(Qt::ISODate)}});
            continue;
        }
        QJsonObject line{{"cursor"_L1, row.entry.cursor}};
        if (row.workedSeconds >= 0)
            line.insert("worked_seconds"_L1, row.workedSeconds);
        lines.append(line);
    }
    COMPARE_WITH_CASE(lines);
}

void ViewCasesTest::readsTurns_data()
{
    addSharedCases(u"timeline.json"_s, {u"entries"_s, u"now"_s, u"utc_offset"_s},
                   {u"is_complete"_s, u"open"_s, u"look"_s});
}

void ViewCasesTest::readsTurns()
{
    const QJsonObject input = caseInput();
    const Time now = timeFromText(input.value("now"_L1).toString());
    QVERIFY(isSet(now));
    const TimeZoneOf here(input.value("utc_offset"_L1).toString());
    QSet<QString> open;
    const QJsonArray opened = input.value("open"_L1).toArray();
    for (const auto &cursor : opened)
        open.insert("turn:"_L1 + cursor.toString());
    QJsonArray rows;
    for (const TimelineRow &row : timelineRows(ActivityPage::fromJson(input).entries,
                                               input.value("is_complete"_L1).toBool(true), open,
                                               timeFromText(input.value("look"_L1).toString())))
        rows.append(told(row, now));
    COMPARE_WITH_CASE(rows);
}

void ViewCasesTest::leavesOutOldProjects_data()
{
    addSharedCases(u"old_projects.json"_s, {u"now"_s, u"sessions"_s}, {u"looks"_s});
}

void ViewCasesTest::leavesOutOldProjects()
{
    const QJsonObject input = caseInput();
    const Time now = timeFromText(input.value("now"_L1).toString());
    QVERIFY(isSet(now));
    QHash<QString, SessionPointer> sessions;
    const QJsonArray given = input.value("sessions"_L1).toArray();
    for (const auto &value : given) {
        const Session session = Session::fromJson(value.toObject());
        sessions.insert(session.id, std::make_shared<const KnownSession>(KnownSession{session}));
    }
    QStringList old =
        oldProjects(sessions, PillLooks::fromJson(input.value("looks"_L1).toArray()), now).values();
    old.sort();
    COMPARE_WITH_CASE(QJsonArray::fromStringList(old));
}

void ViewCasesTest::searches_data()
{
    addSharedCases(u"search.json"_s, {u"search"_s, u"session"_s});
}

void ViewCasesTest::searches()
{
    const QJsonObject input = caseInput();
    COMPARE_WITH_CASE(SessionSearch(input.value("search"_L1).toString())
                          .matches(Session::fromJson(input.value("session"_L1).toObject())));
}

void ViewCasesTest::searchesNotes_data()
{
    addSharedCases(u"attention/search.json"_s, {u"search"_s, u"session"_s});
}

void ViewCasesTest::countsOn_data()
{
    addSharedCases(u"times.json"_s, {u"session"_s, u"received_at"_s, u"now"_s});
}

void ViewCasesTest::countsOn()
{
    const QJsonObject input = caseInput();
    const Time received = timeFromText(input.value("received_at"_L1).toString());
    const Time now = timeFromText(input.value("now"_L1).toString());
    QVERIFY(isSet(received) && isSet(now));
    const WorkTimes times =
        timesAt({Session::fromJson(input.value("session"_L1).toObject()), received}, now);
    COMPARE_WITH_CASE((QJsonObject{{"worked"_L1, times.worked},
                                   {"waiting"_L1, times.waiting},
                                   {"idle"_L1, times.idle},
                                   {"background"_L1, times.background}}));
}

void ViewCasesTest::readsOldSettings_data()
{
    addSharedCases(u"old_settings.json"_s, {u"settings"_s});
}

void ViewCasesTest::readsOldSettings()
{
    COMPARE_WITH_CASE(panelWithOneStatus(caseInput().value("settings"_L1).toObject()));
}

void ViewCasesTest::asksForHours_data()
{
    addSharedCases(u"hours_settings.json"_s, {u"settings"_s});
}

void ViewCasesTest::asksForHours()
{
    const FilterSettings settings =
        FilterSettings::fromJson(caseInput().value("settings"_L1).toObject());
    QJsonArray columns;
    for (const GroupLevel level : settings.columns)
        columns.append(toText(level));
    COMPARE_WITH_CASE((QJsonObject{{"filter"_L1, settings.filter.toJson()},
                                   {"count"_L1, settings.count.value_or(HoursCount()).toJson()},
                                   {"columns"_L1, columns}}));
}

void ViewCasesTest::listsHours_data()
{
    addSharedCases(u"hours.json"_s, {u"answer"_s});
}

void ViewCasesTest::listsHours()
{
    const HourRows shown = rowsOf(HoursDay::fromJson(caseInput().value("answer"_L1).toObject()));
    QJsonArray hours;
    for (const HourRow &row : shown.rows) {
        if (row.isHeading) {
            hours.append(toJson(row));
            continue;
        }
        QVERIFY(!hours.isEmpty());
        QJsonObject hour = hours.last().toObject();
        QJsonArray sessions = hour.value("sessions"_L1).toArray();
        sessions.append(toJson(row));
        hour.insert("sessions"_L1, sessions);
        hours.replace(hours.size() - 1, hour);
    }
    COMPARE_WITH_CASE(
        (QJsonObject{{"counted_seconds"_L1, shown.countedSeconds}, {"hours"_L1, hours}}));
}

void ViewCasesTest::showsUsage_data()
{
    addSharedCases(u"usage.json"_s,
                   {u"usage"_s, u"sessions"_s, u"settings"_s, u"now"_s, u"utc_offset"_s});
}

void ViewCasesTest::showsUsage()
{
    const QJsonObject input = caseInput();
    const Time now = timeFromText(input.value("now"_L1).toString());
    QVERIFY(isSet(now));
    QList<UsageReading> readings;
    const QJsonArray given = input.value("usage"_L1).toArray();
    for (const auto &value : given)
        readings.append(UsageReading::fromJson(value.toObject()));
    const TimeZoneOf here(input.value("utc_offset"_L1).toString());
    const std::vector<UsageRow> rows =
        rowsOf(readings, sessionsOf(input.value("sessions"_L1).toArray()),
               UsageSettings::fromJson(input.value("settings"_L1).toObject()), now);
    QJsonArray accounts;
    QJsonObject account;
    QJsonArray limits;
    for (const UsageRow &row : rows) {
        switch (row.kind) {
        case UsageRow::Kind::Account:
            account = {{"title"_L1, row.title()},
                       {"agent"_L1, texts::agent(row.agent)},
                       {"sessions"_L1, row.sessions},
                       {"read"_L1, texts::readAgo(row.takenAt, now)}};
            put(account, "old"_L1, row.isOld);
            limits = {};
            break;
        case UsageRow::Kind::Limit: {
            QJsonObject limit{{"name"_L1, texts::usageLimit(row.limit)},
                              {"text"_L1, texts::usageOf(row.limit, now)}};
            if (row.shown == UsageLimit::Shown::Used)
                limit.insert("used"_L1, *row.limit.used);
            limits.append(limit);
            break;
        }
        case UsageRow::Kind::Trouble:
            account.insert("trouble"_L1, texts::usageTrouble(row.trouble, row.agent));
            break;
        }
        if (row.isLast) {
            if (!limits.isEmpty())
                account.insert("limits"_L1, limits);
            accounts.append(account);
        }
    }
    COMPARE_WITH_CASE(accounts);
}

void ViewCasesTest::listsSubagents_data()
{
    addSharedCases(u"subagents.json"_s, {u"session"_s, u"now"_s});
}

void ViewCasesTest::listsSubagents()
{
    const QJsonObject input = caseInput();
    const SubagentList subagents =
        subagentsOf(Session::fromJson(input.value("session"_L1).toObject()),
                    timeFromText(input.value("now"_L1).toString()));
    QJsonArray lines;
    for (const SubagentLine &one : subagents.lines) {
        QJsonObject line;
        put(line, "name"_L1, one.name);
        put(line, "about"_L1, one.about);
        put(line, "depth"_L1, qint64(one.depth));
        put(line, "asks"_L1, one.asks);
        put(line, "over"_L1, one.isOver());
        lines.append(line);
    }
    QJsonObject shown;
    if (!lines.isEmpty())
        shown.insert("lines"_L1, lines);
    put(shown, "others"_L1, subagents.others);
    COMPARE_WITH_CASE(shown);
}

void ViewCasesTest::writesShortTexts_data()
{
    addSharedCases(u"text.json"_s, u"text"_s,
                   {{u"tokens"_s, {u"count"_s}},
                    {u"percent"_s, {u"part"_s, u"all"_s}},
                    {u"age"_s, {u"then"_s, u"now"_s}},
                    {u"duration"_s, {u"seconds"_s}},
                    {u"silence"_s, {u"seconds"_s}},
                    {u"checks_left"_s, {u"seconds"_s}},
                    {u"least_left"_s, {u"seconds"_s}},
                    {u"wait_left"_s, {u"seconds"_s}},
                    {u"max_age"_s, {u"seconds"_s}},
                    {u"clock"_s, {u"time"_s, u"utc_offset"_s}},
                    {u"moment"_s, {u"time"_s, u"now"_s, u"utc_offset"_s}},
                    {u"day"_s, {u"day"_s, u"today"_s}},
                    {u"state"_s, {u"state"_s}},
                    {u"status"_s, {u"kind"_s}},
                    {u"reason"_s, {u"status"_s}},
                    {u"badge"_s, {u"session"_s}},
                    {u"background"_s, {u"subagents"_s, u"wait_pr"_s, u"background"_s}},
                    {u"activity"_s, {u"entry"_s}},
                    {u"activity_reason"_s, {u"entry"_s}},
                    {u"notice"_s, {u"kind"_s}},
                    {u"asked"_s, {u"reason"_s, u"question"_s}},
                    {u"agent"_s, {u"agent"_s}},
                    {u"app"_s, {u"agent"_s}},
                    {u"unseen"_s, {u"since"_s, u"now"_s, u"utc_offset"_s}},
                    {u"model"_s, {u"tokens"_s}},
                    {u"cache"_s, {u"session"_s, u"now"_s, u"utc_offset"_s}},
                    {u"forge_trouble"_s, {u"trouble"_s, u"now"_s, u"utc_offset"_s}},
                    {u"counted"_s, {u"count"_s}}});
}

void ViewCasesTest::writesShortTexts()
{
    const QJsonObject input = caseInput();
    const auto text = [&input](QLatin1StringView key) { return input.value(key).toString(); };
    const auto number = [&input](QLatin1StringView key) { return input.value(key).toInteger(); };
    const auto time = [&](QLatin1StringView key) { return timeFromText(text(key)); };
    const auto day = [&](QLatin1StringView key) {
        return QDate::fromString(text(key), Qt::ISODate);
    };
    const QString what = text("text"_L1);
    QString written;
    if (what == "tokens"_L1) {
        written = texts::count(number("count"_L1));
    } else if (what == "percent"_L1) {
        written = texts::percent(number("part"_L1), number("all"_L1));
    } else if (what == "age"_L1) {
        written = texts::age(time("then"_L1), time("now"_L1));
    } else if (what == "duration"_L1) {
        written = texts::duration(number("seconds"_L1));
    } else if (what == "silence"_L1) {
        written = texts::silence(number("seconds"_L1));
    } else if (what == "checks_left"_L1) {
        written = texts::timeLeft(int(number("seconds"_L1)));
    } else if (what == "least_left"_L1) {
        written = texts::leastLeft(int(number("seconds"_L1)));
    } else if (what == "wait_left"_L1) {
        written = texts::waitLeft(int(number("seconds"_L1)));
    } else if (what == "max_age"_L1) {
        written = texts::maxAge(std::chrono::seconds(number("seconds"_L1)));
    } else if (what == "clock"_L1) {
        const TimeZoneOf here(text("utc_offset"_L1));
        written = texts::clock(time("time"_L1));
    } else if (what == "moment"_L1) {
        const TimeZoneOf here(text("utc_offset"_L1));
        written = texts::moment(time("time"_L1), time("now"_L1));
    } else if (what == "day"_L1) {
        QVERIFY(day("day"_L1).isValid() && day("today"_L1).isValid());
        written = texts::day(day("day"_L1), day("today"_L1));
    } else if (what == "state"_L1) {
        const auto state = sessionStateFromText(text("state"_L1));
        QVERIFY(state);
        written = texts::state(*state);
    } else if (what == "status"_L1) {
        const auto kind = statusKindFromText(text("kind"_L1));
        QVERIFY(kind);
        written = texts::status(*kind);
    } else if (what == "reason"_L1) {
        written = statusReason(WorkStatus::fromJson(input.value("status"_L1).toObject()));
    } else if (what == "badge"_L1) {
        written = texts::status(Session::fromJson(input.value("session"_L1).toObject()));
    } else if (what == "background"_L1) {
        written = texts::background(int(number("subagents"_L1)), text("wait_pr"_L1),
                                    input.value("background"_L1).toBool());
    } else if (what == "activity"_L1) {
        written = texts::activity(Activity::fromJson(input.value("entry"_L1).toObject()));
    } else if (what == "activity_reason"_L1) {
        written = texts::reason(Activity::fromJson(input.value("entry"_L1).toObject()));
    } else if (what == "notice"_L1) {
        Activity entry;
        entry.kind = ActivityKind::Notice;
        entry.detail = text("kind"_L1);
        written = texts::notice(entry);
    } else if (what == "asked"_L1) {
        written = askedText(text("reason"_L1), text("question"_L1));
    } else if (what == "agent"_L1) {
        written = texts::agent(text("agent"_L1));
    } else if (what == "app"_L1) {
        written = texts::app(text("agent"_L1));
    } else if (what == "unseen"_L1) {
        const TimeZoneOf here(text("utc_offset"_L1));
        written = texts::unseen(time("since"_L1), time("now"_L1));
    } else if (what == "model"_L1) {
        written = texts::model(Tokens::fromJson(input.value("tokens"_L1).toObject()));
    } else if (what == "cache"_L1) {
        const TimeZoneOf here(text("utc_offset"_L1));
        written = texts::cacheNote(Session::fromJson(input.value("session"_L1).toObject()),
                                   time("now"_L1));
    } else if (what == "forge_trouble"_L1) {
        const TimeZoneOf here(text("utc_offset"_L1));
        written = texts::forgeTrouble(ForgeTrouble::fromJson(input.value("trouble"_L1).toObject()),
                                      time("now"_L1));
    } else if (what == "counted"_L1) {
        written = texts::counted(HoursCount::fromJson(input.value("count"_L1).toObject()));
    } else {
        QFAIL("this text is not written here");
    }
    COMPARE_WITH_CASE(written);
}

void ViewCasesTest::writesOfAttention_data()
{
    addSharedCases(u"attention/text.json"_s, {u"text"_s, u"now"_s},
                   {u"since"_s, u"attention"_s, u"session"_s});
}

void ViewCasesTest::writesOfAttention()
{
    const QJsonObject input = caseInput();
    const Time now = timeFromText(input.value("now"_L1).toString());
    QVERIFY(isSet(now));
    if (input.value("text"_L1) == "lasting"_L1) {
        COMPARE_WITH_CASE(texts::lasting(timeFromText(input.value("since"_L1).toString()), now));
        return;
    }
    QCOMPARE(input.value("text"_L1).toString(), u"level"_s);
    const Session session = Session::fromJson(input.value("session"_L1).toObject());
    QVERIFY(session.attention);
    COMPARE_WITH_CASE(
        texts::attention(AttentionChoices::fromJson(input.value("attention"_L1).toObject()),
                         *session.attention, now));
}

QTEST_GUILESS_MAIN(ViewCasesTest)
#include "tst_viewcases.moc"
