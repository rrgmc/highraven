#include "platform/channel/SharedMenu.h"

#include <QJsonArray>
#include <QJsonObject>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// Far more than there are.
constexpr qsizetype kMostLines = 16;
constexpr qsizetype kMostEntries = 32;
constexpr qsizetype kLongestText = 200;

} // namespace

QJsonObject toJson(const SharedMenu &menu)
{
    QJsonArray entries;
    for (const SharedMenu::Entry &entry : menu.entries) {
        QJsonObject json{
            {"id"_L1, entry.id}, {"text"_L1, entry.text}, {"enabled"_L1, entry.enabled}};
        if (entry.on)
            json.insert("on"_L1, *entry.on);
        entries.append(json);
    }
    return {{"lines"_L1, QJsonArray::fromStringList(menu.lines)}, {"entries"_L1, entries}};
}

SharedMenu sharedMenuFrom(const QJsonObject &json)
{
    SharedMenu menu;
    const QJsonArray lines = json.value("lines"_L1).toArray();
    for (const QJsonValue &text : lines) {
        if (menu.lines.size() == kMostLines)
            break;
        menu.lines << text.toString().left(kLongestText);
    }
    const QJsonArray entries = json.value("entries"_L1).toArray();
    for (const QJsonValue &value : entries) {
        if (menu.entries.size() == kMostEntries)
            break;
        const QJsonObject from = value.toObject();
        SharedMenu::Entry entry{.id = from.value("id"_L1).toInt(),
                                .text = from.value("text"_L1).toString().left(kLongestText),
                                .enabled = from.value("enabled"_L1).toBool(true)};
        if (const QJsonValue on = from.value("on"_L1); on.isBool())
            entry.on = on.toBool();
        menu.entries << entry;
    }
    return menu;
}

} // namespace highraven
