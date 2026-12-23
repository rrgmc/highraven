#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QString>

#include <optional>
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
    static constexpr int kMostIcon = 64;

    QString icon; // of the icon set; empty for the field's own
    Shows shows = Shows::Name;
    QString text; // the short one

    // Whether it changes nothing.
    bool isPlain() const { return icon.isEmpty() && shows == Shows::Name; }
    // What to write for this name: nothing for an icon alone.
    QString labelFor(const QString &name) const;

    bool operator==(const PillLook &) const = default;
};

// The look of one pill, as PUT /looks takes it and GET /looks gives it (docs/protocol.md, "Looks").
struct ChosenLook {
    static constexpr int kMostValue = 256;

    QString field; // "agent", "project", "machine" or "account"
    QString value; // "laptop"
    PillLook look;

    QJsonObject toJson() const;
    // For what a caller sends. Gives nothing for what is wrong, and says what in `error`.
    static std::optional<ChosenLook> fromJson(const QJsonObject &json, QString &error);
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
    qsizetype size() const { return m_looks.size(); }
    QList<ChosenLook> all() const;

    // More than anybody has machines, accounts and projects, and few enough to send whole.
    static constexpr int kMost = 1000;

    QJsonArray toJson() const;
    // Skips what it cannot use, and what is over kMost: a newer collector may know more.
    static PillLooks fromJson(const QJsonArray &json);

    bool operator==(const PillLooks &) const = default;

private:
    QMap<std::pair<QString, QString>, PillLook> m_looks;
};

} // namespace highraven
