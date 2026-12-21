#pragma once

#include "secure/Fingerprint.h"

#include <QByteArray>
#include <QString>

#include <optional>

namespace highraven
{

// The two datagrams of discovery. Neither holds a secret, and the answer proves nothing: it says
// which key the collector claims to have, and the HTTPS connection then checks it.

// The whole request. Anything else gets no answer.
inline constexpr QByteArrayView kDiscoveryRequest = "highraven discover v1";

// No answer is larger, so it always fits one datagram.
inline constexpr qsizetype kLargestDiscoveryAnswer = 512;

struct DiscoveryAnswer {
    quint16 port = 0; // of HTTPS, at the address that the answer comes from
    Fingerprint fingerprint;
    QString version;
    QString name;
    bool isOpenForPairing = false;
    // The name of the primary of a secondary, which other computers may report to (docs/one-app.md,
    // "A secondary for other computers"); empty for a primary. Older apps skip it. Shortened, with
    // "…", where the answer would not fit otherwise.
    QString secondaryOf{};

    // As the JSON of the datagram. Nothing for an answer that parse() would refuse.
    std::optional<QByteArray> toDatagram() const;
    static std::optional<DiscoveryAnswer> parse(const QByteArray &datagram);

    friend bool operator==(const DiscoveryAnswer &, const DiscoveryAnswer &) = default;

private:
    bool isValid() const;
};

} // namespace highraven
