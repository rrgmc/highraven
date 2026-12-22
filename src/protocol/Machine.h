#pragma once

#include "protocol/Time.h"

#include <QJsonObject>
#include <QString>

namespace highraven
{

// A machine that is paired with a collector, or a viewer, a phone or tablet, as the collector tells
// it (docs/protocol.md, "API").
struct Machine {
    qint64 id = 0;
    QString name;
    bool isLocal = false;  // the collector's own
    bool isAsking = false; // the one whose token asked
    Time pairedAt{};
    Time lastHeard{}; // kNoTime when it never was
    // Whether its collector is a secondary of this one: "asked", "allowed", or empty for neither
    // (docs/protocol.md, "A secondary's token").
    QString secondary{};
    // Of a computer of the primary that this collector took the place of, which has not moved here
    // yet: that primary's name (docs/protocol.md, "A computer moving"). Its ID is then its place in
    // the list of those, which GET /machines gives as `waiting`.
    QString from{};
    // Whether its collector asks this one to step down for it (docs/protocol.md, "Stepping down"):
    // "asked" while it is still to be made the primary, "took_place" once it was made one, or empty
    // for neither.
    QString stepDown{};
    Time tookPlaceAt{}; // of "took_place": since when
    // A phone or tablet, which only looks (docs/protocol.md, "A viewer's token"). It is never a
    // secondary, nor the collector's own.
    bool isViewer = false;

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
        bool isAllowed = false;     // and the machine's own user has not agreed yet
        bool asksSecondary = false; // to work as a secondary too, which takes a tick of its own
        bool isViewer = false;      // a phone or tablet, which never asks for that

        bool operator==(const Request &) const = default;
    };
    Request request;
    // While it is open, what a phone or tablet scans (docs/protocol.md, "The pairing link"). Empty
    // when the collector knows no address that one could reach.
    QString link{};

    QJsonObject toJson() const;
    static PairingState fromJson(const QJsonObject &json);

    bool operator==(const PairingState &) const = default;
};

} // namespace highraven
