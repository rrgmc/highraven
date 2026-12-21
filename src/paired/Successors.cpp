#include "paired/Successors.h"

#include "secure/ShownName.h"

#include <QJsonArray>
#include <QJsonValue>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// A clock in milliseconds: nothing else is a revision.
std::optional<qint64> revisionIn(const QJsonObject &json)
{
    const qint64 revision = json.value("revision"_L1).toInteger(0);
    if (revision <= 0)
        return std::nullopt;
    return revision;
}

std::optional<TokenHash> hashIn(const QJsonObject &json, QLatin1StringView key)
{
    return TokenHash::fromString(json.value(key).toString());
}

} // namespace

QJsonObject Successor::toJson() const
{
    return {{"name"_L1, name}, {"fingerprint"_L1, id.toString()}};
}

std::optional<Successor> Successor::fromJson(const QJsonValue &json)
{
    const QString name = json["name"_L1].toString();
    const auto id = Fingerprint::fromString(json["fingerprint"_L1].toString());
    if (!id || !isShownName(name) || name.isEmpty())
        return std::nullopt;
    return Successor{name, *id};
}

QJsonObject Successors::toJson() const
{
    QJsonArray list;
    for (const Successor &successor : successors)
        list.append(successor.toJson());
    return {{"revision"_L1, revision}, {"successors"_L1, list}};
}

std::optional<Successors> Successors::fromJson(const QJsonObject &json)
{
    const auto revision = revisionIn(json);
    const QJsonValue list = json.value("successors"_L1);
    if (!revision || !list.isArray())
        return std::nullopt;
    Successors read{*revision, {}};
    for (const auto &value : list.toArray()) {
        const auto successor = Successor::fromJson(value);
        if (!successor)
            return std::nullopt;
        read.successors.append(*successor);
    }
    return read;
}

QJsonObject SuccessorMachines::toJson() const
{
    QJsonArray list;
    for (const Machine &machine : machines) {
        QJsonObject entry{{"name"_L1, machine.name},
                          {"reporter_token"_L1, machine.reporterToken.toString()},
                          {"ui_token"_L1, machine.uiToken.toString()},
                          {"local"_L1, machine.isLocal},
                          {"secondary"_L1, machine.mayBeSecondary}};
        if (machine.collector)
            entry.insert("collector"_L1, machine.collector->toJson());
        list.append(entry);
    }
    return {{"revision"_L1, revision}, {"primary"_L1, primary.toJson()}, {"machines"_L1, list}};
}

std::optional<SuccessorMachines> SuccessorMachines::fromJson(const QJsonObject &json)
{
    const auto revision = revisionIn(json);
    const auto primary = Successor::fromJson(json.value("primary"_L1));
    const QJsonValue list = json.value("machines"_L1);
    if (!revision || !primary || !list.isArray())
        return std::nullopt;
    SuccessorMachines read{*revision, *primary, {}};
    for (const auto &value : list.toArray()) {
        const QJsonObject entry = value.toObject();
        const QString name = entry.value("name"_L1).toString();
        const auto reporter = hashIn(entry, "reporter_token"_L1);
        const auto ui = hashIn(entry, "ui_token"_L1);
        if (name.isEmpty() || !isShownName(name) || !reporter || !ui)
            return std::nullopt;
        Machine machine{name,
                        *reporter,
                        *ui,
                        entry.value("local"_L1).toBool(),
                        entry.value("secondary"_L1).toBool(),
                        std::nullopt};
        if (const QJsonValue collector = entry.value("collector"_L1); !collector.isUndefined()) {
            machine.collector = Successor::fromJson(collector);
            if (!machine.collector)
                return std::nullopt;
        }
        read.machines.append(machine);
    }
    return read;
}

} // namespace highraven
