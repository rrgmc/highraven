#pragma once

#include "protocol/Time.h"

#include <QJsonObject>
#include <QString>

namespace highraven
{

// A machine that is paired with a collector, as the collector tells it (docs/protocol.md, "API").
struct Machine {
    qint64 id = 0;
    QString name;
    bool isLocal = false;  // the collector's own
    bool isAsking = false; // the one whose token asked
    Time pairedAt{};
    Time lastHeard{}; // kNoTime when it never was

    QJsonObject toJson() const;
    static Machine fromJson(const QJsonObject &json);

    bool operator==(const Machine &) const = default;
};

// What the collector's side of pairing shows its user: whether it is open, and the machine that
// asks, with the number to compare.
struct PairingState {
    bool isOpen = false;
    int secondsLeft = 0;
    // Why it is not open: "not_opened", "by_user", "expired", "too_many_tries" or "paired".
    QString whyClosed;

    struct Request {
        QString id; // empty when no machine asks
        QString machine;
        QString number;
        bool isAllowed = false; // and the machine's own user has not agreed yet

        bool operator==(const Request &) const = default;
    };
    Request request;

    QJsonObject toJson() const;
    static PairingState fromJson(const QJsonObject &json);

    bool operator==(const PairingState &) const = default;
};

} // namespace highraven
