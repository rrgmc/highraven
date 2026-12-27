#pragma once

#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

class QJsonObject;

namespace highraven
{

// What one program shows of the menu of another: the UI's part in the collector's icon
// (SharedIcon.h), and the collector's menu in the UI's menu bar (tray/MenuHost.h). As JSON:
//
//   {"lines":[...],"entries":[{"id":0,"text":"...","enabled":true,"on":false}]}
struct SharedMenu {
    struct Entry {
        int id = 0;
        QString text;
        bool enabled = true;
        std::optional<bool> on = {}; // a switch, and how it is

        bool operator==(const Entry &) const = default;
    };
    QStringList lines;
    QList<Entry> entries;

    bool operator==(const SharedMenu &) const = default;
};

QJsonObject toJson(const SharedMenu &menu);
// Takes no more, and no longer texts, than a menu has room for.
SharedMenu sharedMenuFrom(const QJsonObject &json);

} // namespace highraven
