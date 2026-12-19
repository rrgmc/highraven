#pragma once

#include <QKeySequence>
#include <QString>

namespace highraven
{

// What the user chose for the whole app, in ui/config.json. All of it is off at first.
struct UiSettings {
    bool closeToTray = false;    // closing the window hides the app, and it goes on
    bool minimiseToTray = false; // a minimised window leaves the taskbar or the Dock
    QKeySequence globalKey = {}; // shows or hides the app from any program

    // The icon is there only while something hides to it.
    bool needsTray() const { return closeToTray || minimiseToTray || !globalKey.isEmpty(); }

    // The defaults when there is no file, or it cannot be read.
    static UiSettings load(const QString &file);
    // Keeps what else the file holds, such as the settings of a newer version.
    bool save(const QString &file, QString *error = nullptr) const;

    bool operator==(const UiSettings &) const = default;
};

} // namespace highraven
