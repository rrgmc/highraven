#include "protocol/MachineLoad.h"

#include "protocol/Json.h"

namespace highraven
{

using namespace Qt::StringLiterals;

QJsonObject MachineLoad::toJson() const
{
    QJsonObject json;
    put(json, "machine"_L1, machine);
    if (cpu)
        json.insert("cpu"_L1, *cpu); // 0 says something here
    if (memory)
        json.insert("memory"_L1, *memory);
    put(json, "taken_at"_L1, takenAt);
    return json;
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
    MachineLoad load;
    load.machine = json.value("machine"_L1).toString();
    load.cpu = wholeNumberAt(json, "cpu"_L1, 0, 100);
    load.memory = wholeNumberAt(json, "memory"_L1, 0, 100);
    load.takenAt = timeAt(json, "taken_at"_L1);
    return load;
}

} // namespace highraven
