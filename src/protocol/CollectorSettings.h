#pragma once

#include "protocol/Category.h"
#include "protocol/NoticeRules.h"
#include "protocol/NtfyAddress.h"
#include "protocol/PillLook.h"
#include "protocol/Rules.h"
#include "protocol/Time.h"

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
    // The collector that a secondary copies them from.
    struct Primary {
        QString name;
        QString fingerprint;
        bool operator==(const Primary &) const = default;
    };

    // How a secondary's copying goes (docs/protocol.md, "Settings").
    struct Copy {
        QString state; // "waiting", "copied", "failed", "upgrade", "no_token" or "revoked"
        QString error; // what went wrong, for people; empty when nothing did
        bool operator==(const Copy &) const = default;
    };

    qint64 revision = 0; // grows with each change of what follows
    QString role =
        QStringLiteral("primary"); // or "secondary"; a config.json without one is primary
    // For a secondary: the primary, and when its settings were copied last, or never yet. A
    // secondary refuses every change of them (docs/protocol.md, "Settings").
    std::optional<Primary> primary;
    Time copiedAt = kNoTime;
    std::optional<Copy> copy;            // a secondary's alone
    Categories categories;               // as GET /categories gives them
    QMap<QString, QString> accountNames; // by the account's ID
    PillLooks looks;                     // of the pills, as GET /looks gives them
    Rules rules;
    NoticeRules notices; // "notify"
    NtfyAddress ntfy;    // never with its token
    bool hasNtfyToken = false;

    QJsonObject toJson() const;
    // What a newer collector adds is skipped. Gives nothing for what is wrong, and says what in
    // `error`.
    static std::optional<SharedSettings> fromJson(const QJsonObject &json, QString &error);

    bool isSecondary() const { return role == QLatin1StringView("secondary"); }
};

// What GET /settings/own gives: what is this collector's alone, which only its owner sees.
struct OwnSettings {
    QString name;
    QString listen;                           // as CollectorConfig has it: empty for every address
    quint16 port = 0;                         // the one it is to listen on; 0 for any free one
    QString role = QStringLiteral("primary"); // "secondary" or "off" as config.json says it
    // A secondary's switch: other computers may report to it (docs/one-app.md, "A secondary for
    // other computers"). Only a secondary has it; a primary always takes them.
    bool otherComputers = false;
    bool restart = false; // config.json says another than the collector runs with

    QJsonObject toJson() const;
    // Without "restart", which only an answer has.
    QJsonObject changesFrom(const OwnSettings &before) const;
    static OwnSettings fromJson(const QJsonObject &json);
    bool operator==(const OwnSettings &) const = default;
};

} // namespace highraven
