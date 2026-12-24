#pragma once

#include "ui/data/PanelSettings.h"

#include <QJsonObject>
#include <QMap>
#include <QString>

#include <array>

namespace highraven
{

// What lists give to groups, and what their menu offers. In an order that keeps the first ones far
// apart, as most lists have only a few groups.
struct NamedColour {
    const char *colour;
    const char *name; // translated by SessionCommands
};
inline constexpr std::array kGroupPalette{
    NamedColour{"#3b82f6", QT_TRANSLATE_NOOP("SessionCommands", "Blue")},
    NamedColour{"#ec4899", QT_TRANSLATE_NOOP("SessionCommands", "Pink")},
    NamedColour{"#14b8a6", QT_TRANSLATE_NOOP("SessionCommands", "Teal")},
    NamedColour{"#eab308", QT_TRANSLATE_NOOP("SessionCommands", "Yellow")},
    NamedColour{"#8b5cf6", QT_TRANSLATE_NOOP("SessionCommands", "Violet")},
    NamedColour{"#22c55e", QT_TRANSLATE_NOOP("SessionCommands", "Green")},
    NamedColour{"#f97316", QT_TRANSLATE_NOOP("SessionCommands", "Orange")},
    NamedColour{"#06b6d4", QT_TRANSLATE_NOOP("SessionCommands", "Cyan")},
    NamedColour{"#a16207", QT_TRANSLATE_NOOP("SessionCommands", "Brown")},
    NamedColour{"#6366f1", QT_TRANSLATE_NOOP("SessionCommands", "Indigo")},
    NamedColour{"#84cc16", QT_TRANSLATE_NOOP("SessionCommands", "Lime")},
    NamedColour{"#64748b", QT_TRANSLATE_NOOP("SessionCommands", "Slate")}};

// The colours that groups have in every session list of this computer, by what they are the group
// of: those that the user chose, and those that a list gave them so that each has another one.
class GroupColours
{
public:
    // "#3b82f6", or empty.
    QString chosen(GroupLevel level, const QString &value) const;
    QString given(GroupLevel level, const QString &value) const;

    // An empty colour takes it away.
    void choose(GroupLevel level, const QString &value, const QString &colour);
    // Gives the group the colour that the fewest others of its level have. It keeps that one from
    // then on, so that it is known by it. False when it has one already.
    bool give(GroupLevel level, const QString &value);

    static GroupColours fromJson(const QJsonObject &json);
    QJsonObject toJson() const;

    bool operator==(const GroupColours &) const = default;

private:
    using ByGroup = QMap<QString, QString>; // "project=example/shop": "#3b82f6"

    ByGroup m_chosen;
    ByGroup m_given;
};

} // namespace highraven
