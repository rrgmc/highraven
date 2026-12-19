#pragma once

#include "protocol/Session.h"

namespace highraven
{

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

// How a session that worked in an hour spent it.
struct HourSession {
    QString sessionId;
    QString title;
    QString project;
    QString machine;
    WorkTimes times;

    QJsonObject toJson() const;
    static HourSession fromJson(const QJsonObject &json);
};

// One hour: its digest and its working time (docs/collector.md, "Hours and the digest").
struct Hour {
    Time start{};
    Time end{};
    bool isCurrent = false;
    QList<DigestLine> lines; // by machine, project, then newest first; none in a quiet hour
    // At the end of the hour, or now.
    int needsInput = 0;
    int stuck = 0;
    int ended = 0; // during the hour
    // Sessions that work at once add up, so it can pass the hour.
    qint64 workedSeconds = 0;
    QList<HourSession> sessions; // most work first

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
