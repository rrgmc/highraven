#pragma once

#include "protocol/Time.h"

#include <QJsonObject>
#include <QList>
#include <QString>

#include <chrono>
#include <optional>

namespace highraven
{

// What one reading said, for the history of a computer.
struct LoadReading {
    Time takenAt{};
    std::optional<int> cpu = {}; // as in MachineLoad
    std::optional<int> memory = {};

    QJsonObject toJson() const;
    static LoadReading fromJson(const QJsonObject &json);

    bool operator==(const LoadReading &) const = default;
};

// How busy a computer is, as its watcher read it (docs/protocol.md, "Computer load").
struct MachineLoad {
    // From then on it is shown as old: the computer stopped telling.
    static constexpr auto kOld = std::chrono::minutes(2);

    // How far the history reaches back from the newest reading, and how many it has at most: twice
    // as many as a watcher sends in that time.
    static constexpr auto kHistory = std::chrono::hours(1);
    static constexpr qsizetype kMostInHistory = 240;

    // In percent, 0 to 100. Nothing for one that could not be read, which is not 0.
    std::optional<int> cpu = {};    // of all cores together
    std::optional<int> memory = {}; // in use, of all there is

    // What the collector adds.
    QString machine = {};
    Time takenAt{}; // when it came in, by the collector's clock
    // The readings of the last hour with this one, the oldest first. Only GET /load has them: the
    // stream leaves them out, and who follows it adds each reading by itself.
    QList<LoadReading> history = {};

    // Puts this reading at the end of these, which become its history.
    void addToHistory(QList<LoadReading> before);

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
