#pragma once

#include "protocol/Time.h"

#include <QJsonObject>
#include <QString>

#include <chrono>
#include <optional>

namespace highraven
{

// How busy a computer is, as its watcher read it (docs/protocol.md, "Computer load").
struct MachineLoad {
    // From then on it is shown as old: the computer stopped telling.
    static constexpr auto kOld = std::chrono::minutes(2);

    // In percent, 0 to 100. Nothing for one that could not be read, which is not 0.
    std::optional<int> cpu = {};    // of all cores together
    std::optional<int> memory = {}; // in use, of all there is

    // What the collector adds.
    QString machine = {};
    Time takenAt{}; // when it came in, by the collector's clock

    bool isOldAt(Time now) const { return now - takenAt > kOld; }

    QJsonObject toJson() const;
    // For what a watcher sends: the two percentages alone. Gives nothing for what is wrong, and
    // says what in `error`.
    static std::optional<MachineLoad> checked(const QJsonObject &json, QString &error);
    // For what a collector gives: leaves out a percentage that is none.
    static MachineLoad fromJson(const QJsonObject &json);

    bool operator==(const MachineLoad &) const = default;
};

} // namespace highraven
