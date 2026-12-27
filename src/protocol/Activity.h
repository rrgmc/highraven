#pragma once

#include "protocol/Session.h"

namespace highraven
{

// What kind of thing happened (docs/collector.md, "Activity").
enum class ActivityKind {
    Start,   // the session opened or resumed
    State,   // its state changed, or it moved again after being possibly stuck
    Stuck,   // it went possibly stuck
    Summary, // a new summary
    Notice,  // the collector sent a notice
    End,     // it closed
    // The details, which only a timeline has, and only when it is asked for them.
    Need,   // it asked me something, or its turn failed
    Steps,  // it finished steps of its list of tasks
    Pull,   // it linked a pull request
    Tag,    // it pushed a tag
    Compact // its context was compacted
};

QString toText(ActivityKind kind);
std::optional<ActivityKind> activityKindFromText(QStringView text);
// Whether it is one of the details.
bool isDetail(ActivityKind kind);

// One entry of the activity feed, or of a session's timeline.
struct Activity {
    QString cursor; // its place in the feed, for the next page; treat it as opaque
    Time time{};
    ActivityKind kind = ActivityKind::State;
    SessionState state = SessionState::Unknown; // after it
    bool isInferred = false;                    // that state is a guess
    std::optional<SessionState> from;           // before it, for State
    bool isMyPrompt = false;                    // for State: a prompt of mine changed it
    QString summary;                            // for Summary
    SummarySource summarySource = SummarySource::None;
    // How it started, why it ended, why a wait on CI ended ("cap", "merged", "closed", "failed",
    // "conflict", "changes_requested"), that its work in the background went quiet ("quiet"),
    // or a notice's kind.
    QString detail;
    QString question; // for Notice and Need: what the session waited on, when it asked something
    QString reason;   // for Notice and Need: what it waited for, as Needs::reason has it
    std::optional<Failure> failure; // for Notice and Need: why the turn failed
    QString tool;                   // for Need: the tool that waits for my approval
    QStringList steps;              // for Steps: their texts
    QString pull;                   // for Pull: its URL
    bool isMerged = false;          // for Pull, only in sinceLook()
    QString repo;                   // for Tag: "github.com/example/shop"
    QString tag;                    // for Tag: its name
    SessionStatus status;           // for a Notice that tells of it
    // What a Background entry waits on.
    int subagents = 0;
    QString waitPr;
    bool background = false;

    // The session, as it is now.
    QString sessionId;
    QString title;
    QString project;
    QString machine;
    QString account;

    QJsonObject toJson() const;
    static Activity fromJson(const QJsonObject &json);
    bool operator==(const Activity &) const = default;
};

// What happened since I looked at a session, for its details: the steps that it finished in one
// entry, the pull requests that it linked or that were merged, what it asked, and its newest
// summary (docs/protocol.md, "Since I last looked"). `entries` are of its timeline, newest first,
// with the details. Empty for a session that I never looked at.
QList<Activity> sinceLook(const QList<Activity> &entries, const QList<RepoStatus> &forge,
                          Time look);

// A page of the feed, newest first: GET /activity.
struct ActivityPage {
    QList<Activity> entries;
    QString more;    // the `before` of the next page; empty on the last one
    Time logStart{}; // the log has nothing older; not set when nothing was deleted yet

    QJsonObject toJson() const;
    static ActivityPage fromJson(const QJsonObject &json);
};

// A session's day, by the collector's own clock and time zone.
struct WorkDay {
    QString day; // "2026-12-18"
    WorkTimes times;

    QJsonObject toJson() const;
    static WorkDay fromJson(const QJsonObject &json);
};

// A page of one session's timeline: GET /sessions/{id}/history.
struct SessionHistory {
    ActivityPage page;
    bool startIsCut = false; // the session is older than what the log still has
    QList<WorkDay> days;     // newest first, without the days that it did not live in

    QJsonObject toJson() const;
    static SessionHistory fromJson(const QJsonObject &json);
};

} // namespace highraven
