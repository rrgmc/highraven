#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>

namespace highraven
{

// One of the accounts that sessions run under, as GET /accounts gives it (docs/collector.md,
// "Accounts"). Two of them can have one name, and then they are shown as one.
struct Account {
    // Where it is signed in.
    struct Place {
        QString machine;
        QString place; // "~/.claude-work", "Claude Desktop"

        QJsonObject toJson() const;
        static Place fromJson(const QJsonObject &json);
        bool operator==(const Place &) const = default;
    };

    QString id; // Event::accountId; treat it as opaque
    QString agent;
    QString name; // mine; empty while it has none
    QList<Place> places;

    QJsonObject toJson() const;
    static Account fromJson(const QJsonObject &json);
    bool operator==(const Account &) const = default;
};

// Whether these are more than one, as pills and groups show them: those of one name are one, and so
// are all those without a name.
bool areSeveral(const QList<Account> &accounts);

} // namespace highraven
