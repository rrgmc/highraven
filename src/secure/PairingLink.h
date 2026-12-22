#pragma once

#include "secure/Fingerprint.h"

#include <QHostAddress>
#include <QList>
#include <QString>

#include <optional>

namespace highraven
{

// What the QR code of a collector says to a phone or tablet: where the collector is, what it is
// called, and which key it has (docs/protocol.md, "The pairing link"). It holds no secret.
//
//   highraven:pair?v=1&host=192.0.2.10,198.51.100.4&port=47611&name=Home&key=<fingerprint>
struct PairingLink {
    QList<QHostAddress> hosts; // the likeliest first
    quint16 port = 0;
    QString name;
    Fingerprint fingerprint;

    // Empty when it would lead nowhere: with no address that another device could use, no port or
    // no fingerprint.
    QString toString() const;

    enum class Problem {
        NotALink,    // of anything that this knows
        OtherVersion // one of a newer app: this one has to be updated
    };
    // The collector only writes links. This is for the tests, and says what the apps have to do.
    static std::optional<PairingLink> fromString(const QString &text, Problem *problem = nullptr);

    bool operator==(const PairingLink &) const = default;
};

// Whether a device can use this address to reach another one: not loopback, link-local, a group, or
// everybody.
bool leadsToAnother(const QHostAddress &address);

} // namespace highraven
