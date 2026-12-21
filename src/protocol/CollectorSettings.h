#pragma once

#include "protocol/Category.h"
#include "protocol/NoticeRules.h"
#include "protocol/NtfyAddress.h"
#include "protocol/Rules.h"

#include <QJsonObject>
#include <QMap>
#include <QString>

#include <optional>

namespace highraven
{

// What GET /settings gives (docs/protocol.md, "Settings"): the settings of a collector that a
// secondary copies from its primary. PUT /settings changes `rules`, `notices` and `ntfy`; the rest
// keeps the requests that it has.
struct SharedSettings {
    qint64 revision = 0;                      // grows with each change of what follows
    QString role = QStringLiteral("primary"); // a config.json without one is a primary's
    Categories categories;                    // as GET /categories gives them
    QMap<QString, QString> accountNames;      // by the account's ID
    Rules rules;
    NoticeRules notices; // "notify"
    NtfyAddress ntfy;    // never with its token
    bool hasNtfyToken = false;

    QJsonObject toJson() const;
    // What a newer collector adds is skipped. Gives nothing for what is wrong, and says what in
    // `error`.
    static std::optional<SharedSettings> fromJson(const QJsonObject &json, QString &error);
};

// What GET /settings/own gives: what is this collector's alone, which only its owner sees.
struct OwnSettings {
    QString name;
    QString listen;   // as CollectorConfig has it: empty for every address
    quint16 port = 0; // the one it is to listen on; 0 for any free one
    QString role = QStringLiteral("primary");
    bool restart = false; // config.json says another than the collector runs with

    QJsonObject toJson() const;
    // Without "restart", which only an answer has.
    QJsonObject changesFrom(const OwnSettings &before) const;
    static OwnSettings fromJson(const QJsonObject &json);
    bool operator==(const OwnSettings &) const = default;
};

} // namespace highraven
