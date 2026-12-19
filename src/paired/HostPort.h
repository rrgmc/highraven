#pragma once

#include <QString>

#include <optional>

namespace highraven
{

// Where a collector is reached: a name or an address, and a port.
struct HostPort {
    QString host;
    quint16 port = 0;

    // "home", "home:47611", "192.0.2.7", "[2001:db8::7]:47611" or "2001:db8::7", as a person types
    // it, also with "https://" before it. Nothing for anything else.
    static std::optional<HostPort> parse(const QString &text, quint16 defaultPort);
    QString toString() const;

    bool operator==(const HostPort &) const = default;
};

} // namespace highraven
