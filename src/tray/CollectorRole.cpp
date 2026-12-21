#include "tray/CollectorRole.h"

#include "platform/core/PrivateFiles.h"
#include "platform/core/PrivateWrite.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>

#include <optional>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// The whole file, empty when there is none.
std::optional<QJsonObject> readFile(const AppPaths &paths, QString &error)
{
    QFile file(paths.configFile(App::Collector));
    if (!file.exists())
        return QJsonObject();
    if (!file.open(QIODevice::ReadOnly)) {
        error = u"cannot read the collector's config.json: %1"_s.arg(file.errorString());
        return std::nullopt;
    }
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        error = u"the collector's config.json is not a JSON object, which has to be put right "
                "there first"_s;
        return std::nullopt;
    }
    return document.object();
}

} // namespace

CollectorRoleFile readCollectorRole(const AppPaths &paths)
{
    CollectorRoleFile read;
    const auto json = readFile(paths, read.error);
    if (!json)
        return read;
    const QJsonValue role = json->value("role"_L1);
    read.stated = !role.isUndefined();
    read.name = json->value("name"_L1).toString().trimmed();
    read.role = role.isUndefined() || role == QJsonValue("off"_L1) ? CollectorRole::Off
                : role == QJsonValue("secondary"_L1)               ? CollectorRole::Secondary
                                                                   : CollectorRole::Primary;
    if (read.role == CollectorRole::Secondary) {
        const QJsonValue primary = json->value("primary"_L1);
        read.primary = primary["name"_L1].toString().trimmed();
        read.primaryId = primary["fingerprint"_L1].toString().trimmed();
    }
    return read;
}

bool writeCollectorRole(const AppPaths &paths, CollectorRole role, QString *error, RoleWrite how)
{
    QString problem;
    const auto json = readFile(paths, problem);
    if (!json) {
        if (error)
            *error = problem;
        return false;
    }
    if (how == RoleWrite::Wanted && role == CollectorRole::Off &&
        !QFile::exists(paths.configFile(App::Collector)))
        return true;
    QJsonObject changed = *json;
    changed.insert("role"_L1, role == CollectorRole::Off         ? "off"_L1
                              : role == CollectorRole::Secondary ? "secondary"_L1
                                                                 : "primary"_L1);
    if (changed == *json)
        return true;
    // It can hold tokens.
    return ensurePrivateFolder(paths.dataFolder(App::Collector), error) &&
           writePrivateFile(paths.configFile(App::Collector), QJsonDocument(changed).toJson(),
                            error);
}

bool writeSecondaryRole(const AppPaths &paths, const QString &primaryName, const QString &primaryId,
                        QString *error)
{
    QString problem;
    const auto json = readFile(paths, problem);
    if (!json) {
        if (error)
            *error = problem;
        return false;
    }
    QJsonObject changed = *json;
    changed.insert("role"_L1, "secondary"_L1);
    QJsonObject primary{{"name"_L1, primaryName}, {"fingerprint"_L1, primaryId}};
    const QJsonObject before = json->value("primary"_L1).toObject();
    if (before.value("fingerprint"_L1).toString() == primaryId && before.contains("copied_at"_L1))
        primary.insert("copied_at"_L1, before.value("copied_at"_L1));
    changed.insert("primary"_L1, primary);
    changed.remove("other_computers"_L1);
    if (changed == *json)
        return true;
    return ensurePrivateFolder(paths.dataFolder(App::Collector), error) &&
           writePrivateFile(paths.configFile(App::Collector), QJsonDocument(changed).toJson(),
                            error);
}

CollectorRole roleFromBefore(const CollectorBefore &before)
{
    if (before.service)
        return CollectorRole::Off;
    return before.startsAtSignIn || before.runs ? CollectorRole::Primary : CollectorRole::Off;
}

} // namespace highraven
