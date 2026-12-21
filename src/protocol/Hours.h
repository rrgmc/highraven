#pragma once

#include "protocol/Session.h"

#include <chrono>

namespace highraven
{

// What an Hours panel counts as time, and which sessions it lists in an hour: `count` of GET /hours
// (docs/collector.md, "Hours and the digest"). A field that is left out has its default here.
struct HoursCount {
    enum class List {
        Worked,          // "worked": those whose counted time in it is at least `least`
        SummaryOrWorked, // "summary": those too whose summary changed in it, as before M19
    };

    bool waiting = false;   // the time that it waited for my answer counts too
    bool background = true; // the time while only subagents or its own tasks run is working
    std::chrono::seconds longestWait{30 * 60}; // that a wait counts for; 0 for no limit
    std::chrono::seconds least{60};            // of counted time in an hour, to be listed
    List list = List::Worked;

    // What an answer counts without `count`: working time, with any of it to be listed, and those
    // whose summary changed.
    static HoursCount asBefore();

    QJsonObject toJson() const;
    static HoursCount fromJson(const QJsonObject &json);
    bool operator==(const HoursCount &) const = default;
};

// A session whose summary changed in an hour: one line of the hour's digest.
struct DigestLine {
    QString sessionId;
    QString title;
    QString project;
    QString machine;
    QString summary; // the newest of the hour
    Time summaryAt{};
    SessionState state = SessionState::Unknown; // at the end of the hour, or now
    bool stuck = false;

    QJsonObject toJson() const;
    static DigestLine fromJson(const QJsonObject &json);
};

// How a session that is listed in an hour spent it.
struct HourSession {
    QString sessionId;
    QString title;
    QString project;
    QString machine;
    WorkTimes times;
    qint64 countedSeconds = 0; // what the count asked for counts of `times`

    QJsonObject toJson() const;
    static HourSession fromJson(const QJsonObject &json);
};

// One hour: its digest and its working time (docs/collector.md, "Hours and the digest").
struct Hour {
    Time start{};
    Time end{};
    bool isCurrent = false;
    // Of the listed sessions whose summary changed: by machine, project, then newest first.
    QList<DigestLine> lines;
    // At the end of the hour, or now, of every session that matches the filter, listed or not.
    int needsInput = 0;
    int stuck = 0;
    int ended = 0; // during the hour
    // Of the listed sessions. Sessions that work at once add up, so they can pass the hour.
    qint64 workedSeconds = 0;
    qint64 countedSeconds = 0;
    QList<HourSession> sessions; // the listed ones, the most counted time first

    QJsonObject toJson() const;
    static Hour fromJson(const QJsonObject &json);
};

// A day's hours, newest first, without those in which nothing happened: GET /hours. Days and hours
// are those of the collector's own clock and time zone.
struct HoursDay {
    QString day;      // "2026-12-18"
    QString today;    // the newest day there is
    QString firstDay; // the oldest one that the log reaches
    QList<Hour> hours;

    QJsonObject toJson() const;
    static HoursDay fromJson(const QJsonObject &json);
};

} // namespace highraven
