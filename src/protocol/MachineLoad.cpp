#include "protocol/MachineLoad.h"

#include "protocol/Json.h"

#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

QJsonObject LoadReading::toJson() const
{
    QJsonObject json;
    if (cpu)
        json.insert("cpu"_L1, *cpu); // 0 says something here
    if (memory)
        json.insert("memory"_L1, *memory);
    put(json, "taken_at"_L1, takenAt);
    return json;
}

LoadReading LoadReading::fromJson(const QJsonObject &json)
{
    return {.takenAt = timeAt(json, "taken_at"_L1),
            .cpu = wholeNumberAt(json, "cpu"_L1, 0, 100),
            .memory = wholeNumberAt(json, "memory"_L1, 0, 100)};
}

QJsonObject MachineLoad::toJson() const
{
    QJsonObject json = LoadReading{.takenAt = takenAt, .cpu = cpu, .memory = memory}.toJson();
    put(json, "machine"_L1, machine);
    if (!history.isEmpty())
        json.insert("history"_L1, toJsonArray(history));
    return json;
}

void MachineLoad::addToHistory(QList<LoadReading> before)
{
    history = std::move(before);
    // One of the same time is this one, told again. A later one is of a clock that was set back.
    history.removeIf([this](const LoadReading &reading) {
        return reading.takenAt >= takenAt || takenAt - reading.takenAt > kHistory;
    });
    if (const qsizetype tooMany = history.size() + 1 - kMostInHistory; tooMany > 0)
        history.remove(0, tooMany);
    history.append({.takenAt = takenAt, .cpu = cpu, .memory = memory});
}

std::optional<MachineLoad> MachineLoad::checked(const QJsonObject &json, QString &error)
{
    MachineLoad load;
    load.cpu = wholeNumberAt(json, "cpu"_L1, 0, 100);
    load.memory = wholeNumberAt(json, "memory"_L1, 0, 100);
    if ((json.contains("cpu"_L1) && !load.cpu) || (json.contains("memory"_L1) && !load.memory)) {
        error = u"\"cpu\" or \"memory\" is not a whole number from 0 to 100"_s;
        return std::nullopt;
    }
    if (!load.cpu && !load.memory) {
        error = u"there is neither \"cpu\" nor \"memory\""_s;
        return std::nullopt;
    }
    return load;
}

MachineLoad MachineLoad::fromJson(const QJsonObject &json)
{
    const LoadReading newest = LoadReading::fromJson(json);
    MachineLoad load;
    load.machine = json.value("machine"_L1).toString();
    load.cpu = newest.cpu;
    load.memory = newest.memory;
    load.takenAt = newest.takenAt;
    load.history = fromJsonArray<LoadReading>(json.value("history"_L1).toArray());
    return load;
}

} // namespace highraven
