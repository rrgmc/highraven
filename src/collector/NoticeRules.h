#pragma once

#include "protocol/Session.h"

#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QString>

#include <chrono>
#include <optional>

namespace highraven
{

// "notify" in the collector's config.json: which kinds of notices are on, how long a wait is left
// alone first, and which computers show them (docs/collector.md, "Notifications").
struct NoticeRules {
    enum class Computers {
        InUse, // the one with the latest keyboard or mouse input
        All
    };

    bool needsInput = true;
    bool mayNeedInput = true; // a guess, where the agent does not say so. Only with needsInput
    bool error = false;
    bool stuck = false;
    bool ciFailed = false; // decided from what the forges say
    bool prMerged = false;
    // From the session's status (docs/protocol.md, "Status").
    bool prBlocked = true;
    bool readyToMerge = true;
    bool allMerged = true;
    bool notLanded = false;
    std::chrono::milliseconds after = std::chrono::minutes(1);
    std::chrono::milliseconds mayNeedInputAfter = std::chrono::minutes(3);
    Computers computers = Computers::InUse;

    // Whether the kind of that name, as in Notice::kind, is on.
    bool isOn(QStringView kind) const;
    // How long a wait of that kind is left alone.
    std::chrono::milliseconds afterFor(QStringView kind) const;

    // Reads {"error": true, "after": "2m"}. What is not there keeps its default. Gives nothing for
    // a wrong name or value, and says which in `error`.
    static std::optional<NoticeRules> fromJson(const QJsonValue &json, QString &error);
    // Puts what differs from `before` into `json`, so that fromJson() gives it back.
    void writeChanges(const NoticeRules &before, QJsonObject &json) const;

    bool operator==(const NoticeRules &) const = default;
};

// Something that a session waits for, as long as it does.
struct Wait {
    QString kind; // Notice::kind
    QString id;   // the same on every collector that has the same events
    Time since{}; // by the clock of the session's machine

    bool operator==(const Wait &) const = default;
};

// What the session waits for now, whichever kinds are on. `stateEventId` is the event that put it
// in its state. Possibly stuck is a wait from the last sign of life, so each spell is one.
QList<Wait> openWaits(const Session &session, const QString &stateEventId);

} // namespace highraven
