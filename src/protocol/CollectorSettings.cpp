#include "protocol/CollectorSettings.h"

#include <QJsonArray>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// The way config.json writes the address, which people may read.
const QString kOnlyHere = u"127.0.0.1"_s;

QString listenToText(const QString &listen)
{
    return listen.isEmpty() ? u"*"_s : listen == kOnlyHere ? u"localhost"_s : listen;
}

QString listenFromText(const QString &text)
{
    return text == "*"_L1 ? QString() : text == "localhost"_L1 ? kOnlyHere : text;
}

} // namespace

QJsonObject SharedSettings::toJson() const
{
    QJsonArray accounts;
    for (auto it = accountNames.cbegin(); it != accountNames.cend(); ++it)
        accounts.append(QJsonObject{{"id"_L1, it.key()}, {"name"_L1, it.value()}});
    QJsonObject json{
        {"revision"_L1, revision},
        {"role"_L1, role},
        {"categories"_L1, categories.toJson()},
        {"accounts"_L1, accounts},
        {"looks"_L1, looks.toJson()},
        {"rules"_L1, rules.toJson()},
        {"notify"_L1, notices.toJson()},
        {"ntfy"_L1, QJsonObject{{"address"_L1, ntfy.address()}, {"has_token"_L1, hasNtfyToken}}}};
    if (primary) {
        json.insert("primary"_L1, QJsonObject{{"name"_L1, primary->name},
                                              {"fingerprint"_L1, primary->fingerprint}});
        json.insert("copied_at"_L1,
                    isSet(copiedAt) ? QJsonValue(timeToText(copiedAt)) : QJsonValue::Null);
    }
    if (copy) {
        QJsonObject state{{"state"_L1, copy->state}};
        if (!copy->error.isEmpty())
            state.insert("error"_L1, copy->error);
        json.insert("copy"_L1, state);
    }
    return json;
}

std::optional<SharedSettings> SharedSettings::fromJson(const QJsonObject &json, QString &error)
{
    SharedSettings settings;
    settings.revision = json.value("revision"_L1).toInteger();
    settings.role = json.value("role"_L1).toString(settings.role);
    if (const QJsonValue primary = json.value("primary"_L1); primary.isObject()) {
        settings.primary =
            Primary{primary["name"_L1].toString(), primary["fingerprint"_L1].toString()};
        settings.copiedAt = timeFromText(json.value("copied_at"_L1).toString());
    }
    if (const QJsonValue copy = json.value("copy"_L1); copy.isObject())
        settings.copy = Copy{copy["state"_L1].toString(), copy["error"_L1].toString()};
    settings.categories = Categories::fromJson(json.value("categories"_L1).toObject());
    const QJsonArray accounts = json.value("accounts"_L1).toArray();
    for (const auto &account : accounts) {
        const QString id = account["id"_L1].toString();
        if (!id.isEmpty())
            settings.accountNames.insert(id, account["name"_L1].toString());
    }
    settings.looks = PillLooks::fromJson(json.value("looks"_L1).toArray());
    const auto rules =
        Rules::fromJson(json.value("rules"_L1).toObject(), error, Rules::Unknown::Skip);
    const auto notices =
        NoticeRules::fromJson(json.value("notify"_L1), error, Rules::Unknown::Skip);
    const QJsonObject ntfy = json.value("ntfy"_L1).toObject();
    const auto address = NtfyAddress::fromJson(
        QJsonObject{{"address"_L1, ntfy.value("address"_L1).toString()}}, error);
    if (!rules || !notices || !address)
        return std::nullopt;
    settings.rules = *rules;
    settings.notices = *notices;
    settings.ntfy = *address;
    settings.hasNtfyToken = ntfy.value("has_token"_L1).toBool();
    return settings;
}

QJsonObject OwnSettings::toJson() const
{
    QJsonObject json{{"name"_L1, name},
                     {"listen"_L1, listenToText(listen)},
                     {"port"_L1, port},
                     {"role"_L1, role},
                     {"restart"_L1, restart}};
    if (role == "secondary"_L1)
        json.insert("other_computers"_L1, otherComputers);
    return json;
}

QJsonObject OwnSettings::changesFrom(const OwnSettings &before) const
{
    QJsonObject json;
    if (name != before.name)
        json.insert("name"_L1, name);
    if (listen != before.listen)
        json.insert("listen"_L1, listenToText(listen));
    if (port != before.port)
        json.insert("port"_L1, port);
    if (role != before.role)
        json.insert("role"_L1, role);
    if (otherComputers != before.otherComputers)
        json.insert("other_computers"_L1, otherComputers);
    return json;
}

OwnSettings OwnSettings::fromJson(const QJsonObject &json)
{
    OwnSettings own;
    own.name = json.value("name"_L1).toString();
    own.listen = listenFromText(json.value("listen"_L1).toString(u"*"_s));
    own.port = quint16(json.value("port"_L1).toInt());
    own.role = json.value("role"_L1).toString(own.role);
    own.otherComputers = json.value("other_computers"_L1).toBool();
    own.restart = json.value("restart"_L1).toBool();
    return own;
}

} // namespace highraven
