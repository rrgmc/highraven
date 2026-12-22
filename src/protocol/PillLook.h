#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <QString>

#include <utility>

namespace highraven
{

// How the pill of one agent, project, machine or account looks (docs/pills.md).
struct PillLook {
    enum class Shows {
        Name, // in full
        Text, // the short one
        Icon  // alone
    };
    static constexpr int kMostText = 24;

    QString icon; // of the icon set; empty for the field's own
    Shows shows = Shows::Name;
    QString text; // the short one

    // Whether it changes nothing.
    bool isPlain() const { return icon.isEmpty() && shows == Shows::Name; }
    // What to write for this name: nothing for an icon alone.
    QString labelFor(const QString &name) const;

    bool operator==(const PillLook &) const = default;
};

// The looks that were chosen, each for a field ("machine") and its value ("laptop").
class PillLooks
{
public:
    // A plain one when none was chosen.
    PillLook of(const QString &field, const QString &value) const;
    // A plain one takes away what was chosen.
    void set(const QString &field, const QString &value, const PillLook &look);
    bool isEmpty() const { return m_looks.isEmpty(); }

    QJsonArray toJson() const;
    static PillLooks fromJson(const QJsonArray &json);

    bool operator==(const PillLooks &) const = default;

private:
    QMap<std::pair<QString, QString>, PillLook> m_looks;
};

} // namespace highraven
