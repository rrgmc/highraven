#include "protocol/Hours.h"

#include "protocol/Json.h"

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr QLatin1StringView kWorked = "worked"_L1;
constexpr QLatin1StringView kSummary = "summary"_L1;

std::chrono::seconds secondsAt(const QJsonObject &json, QLatin1StringView key,
                               std::chrono::seconds otherwise)
{
    const QJsonValue value = json.value(key);
    return value.isDouble() ? std::chrono::seconds(std::max<qint64>(0, value.toInteger()))
                            : otherwise;
}

} // namespace

HoursCount HoursCount::asBefore()
{
    HoursCount count;
    count.least = std::chrono::seconds(0);
    count.list = List::SummaryOrWorked;
    return count;
}

QJsonObject HoursCount::toJson() const
{
    return {{"waiting"_L1, waiting},
            {"background"_L1, background},
            {"longest_wait_seconds"_L1, qint64(longestWait.count())},
            {"least_seconds"_L1, qint64(least.count())},
            {"list"_L1, list == List::Worked ? kWorked : kSummary}};
}

HoursCount HoursCount::fromJson(const QJsonObject &json)
{
    HoursCount count;
    count.waiting = json.value("waiting"_L1).toBool(count.waiting);
    count.background = json.value("background"_L1).toBool(count.background);
    count.longestWait = secondsAt(json, "longest_wait_seconds"_L1, count.longestWait);
    count.least = secondsAt(json, "least_seconds"_L1, count.least);
    count.list =
        json.value("list"_L1).toString() == kSummary ? List::SummaryOrWorked : List::Worked;
    return count;
}

QJsonObject DigestLine::toJson() const
{
    QJsonObject json{{"session"_L1, sessionId},
                     {"summary"_L1, summary},
                     {"summary_at"_L1, timeToText(summaryAt)},
                     {"state"_L1, toText(state)}};
    put(json, "title"_L1, title);
    put(json, "project"_L1, project);
    put(json, "machine"_L1, machine);
    put(json, "stuck"_L1, stuck);
    return json;
}

DigestLine DigestLine::fromJson(const QJsonObject &json)
{
    DigestLine line;
    line.sessionId = json.value("session"_L1).toString();
    line.title = json.value("title"_L1).toString();
    line.project = json.value("project"_L1).toString();
    line.machine = json.value("machine"_L1).toString();
    line.summary = json.value("summary"_L1).toString();
    line.summaryAt = timeAt(json, "summary_at"_L1);
    line.state =
        sessionStateFromText(json.value("state"_L1).toString()).value_or(SessionState::Unknown);
    line.stuck = json.value("stuck"_L1).toBool();
    return line;
}

QJsonObject HourSession::toJson() const
{
    QJsonObject json{{"session"_L1, sessionId}};
    put(json, "title"_L1, title);
    put(json, "project"_L1, project);
    put(json, "machine"_L1, machine);
    times.writeTo(json);
    json.insert("counted_seconds"_L1, countedSeconds); // also 0, which says that it counted
    return json;
}

HourSession HourSession::fromJson(const QJsonObject &json)
{
    const WorkTimes times = WorkTimes::readFrom(json);
    // A collector from before M19 counted working time alone.
    return {json.value("session"_L1).toString(),
            json.value("title"_L1).toString(),
            json.value("project"_L1).toString(),
            json.value("machine"_L1).toString(),
            times,
            json.value("counted_seconds"_L1).toInteger(times.worked)};
}

QJsonObject Hour::toJson() const
{
    QJsonObject json{{"start"_L1, timeToText(start)},
                     {"end"_L1, timeToText(end)},
                     {"lines"_L1, toJsonArray(lines)},
                     {"sessions"_L1, toJsonArray(sessions)}};
    put(json, "current"_L1, isCurrent);
    put(json, "needs_input"_L1, qint64(needsInput));
    put(json, "stuck"_L1, qint64(stuck));
    put(json, "ended"_L1, qint64(ended));
    put(json, "worked_seconds"_L1, workedSeconds);
    json.insert("counted_seconds"_L1, countedSeconds);
    return json;
}

Hour Hour::fromJson(const QJsonObject &json)
{
    Hour hour;
    hour.start = timeAt(json, "start"_L1);
    hour.end = timeAt(json, "end"_L1);
    hour.isCurrent = json.value("current"_L1).toBool();
    hour.lines = fromJsonArray<DigestLine>(json.value("lines"_L1).toArray());
    hour.needsInput = json.value("needs_input"_L1).toInt();
    hour.stuck = json.value("stuck"_L1).toInt();
    hour.ended = json.value("ended"_L1).toInt();
    hour.workedSeconds = json.value("worked_seconds"_L1).toInteger();
    hour.countedSeconds = json.value("counted_seconds"_L1).toInteger(hour.workedSeconds);
    hour.sessions = fromJsonArray<HourSession>(json.value("sessions"_L1).toArray());
    return hour;
}

QJsonObject HoursDay::toJson() const
{
    QJsonObject json{{"day"_L1, day}, {"hours"_L1, toJsonArray(hours)}};
    put(json, "today"_L1, today);
    put(json, "first_day"_L1, firstDay);
    return json;
}

HoursDay HoursDay::fromJson(const QJsonObject &json)
{
    return {json.value("day"_L1).toString(), json.value("today"_L1).toString(),
            json.value("first_day"_L1).toString(),
            fromJsonArray<Hour>(json.value("hours"_L1).toArray())};
}

} // namespace highraven
