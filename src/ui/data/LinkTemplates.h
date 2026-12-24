#pragma once

#include <QJsonObject>
#include <QMap>
#include <QString>

namespace highraven
{

// What this computer opens in place of a link to an agent's app, for each account that has a
// template (docs/design.md, "Another program for an account's links"). It is for a program that
// has several accounts of one app, and passes the link on to the right one.
class LinkTemplates
{
public:
    // The template of the account with this ID, or empty.
    QString of(const QString &account) const { return m_templates.value(account); }
    // An empty one takes it away. It is kept as it is given, so ask isValid() first.
    void set(const QString &account, const QString &text);

    // An address with "{link}" in it, which becomes the link, or "{link_encoded}", which becomes
    // the link as a part of a query.
    static bool isValid(const QString &text);

    // The link in the account's template; empty when it has none.
    QString applied(const QString &account, const QString &link) const;

    // Leaves out what is not valid.
    static LinkTemplates fromJson(const QJsonObject &json);
    QJsonObject toJson() const;

    bool operator==(const LinkTemplates &) const = default;

private:
    QMap<QString, QString> m_templates; // by the account's ID
};

} // namespace highraven
