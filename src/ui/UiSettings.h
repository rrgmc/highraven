#pragma once

#include "ui/DockCounts.h"
#include "ui/PageLimits.h"
#include "ui/data/GroupColors.h"
#include "ui/data/LinkTemplates.h"
#include "ui/data/SessionLook.h"

#include <QColor>
#include <QKeySequence>
#include <QString>

namespace highraven
{

// What the user chose for the whole app, in ui/config.json.
struct UiSettings {
    // Closing the window hides the app, and it goes on. So at first, as the notifications show only
    // while it runs.
    bool closeToTray = true;
    bool minimizeToTray = false; // a minimized window leaves the taskbar or the Dock
    QKeySequence globalKey = {}; // shows or hides the app from any program
    QKeySequence nextKey = {};   // goes to the next session that needs the user, from there too
    DockCounts dock = DockCounts::standard();
    bool checkForUpdates = true;      // at most once a day
    bool confirmCloseTab = true;      // of a dashboard in the main window
    PageLimits pages = {};            // of sessions, in tabs of the main window
    LinkTemplates linkTemplates = {}; // of the links to agents' apps, by account
    bool middleClickCustom = true;    // opens such a custom link, not the default one beside it
    QColor windowColor = {};          // of the frame of every window; none is the system's
    GroupColors groupColors = {};     // in every session list. The lists set them, not the dialog

    // The icon is there only while something hides to it.
    bool needsTray() const { return closeToTray || minimizeToTray || !globalKey.isEmpty(); }

    // The defaults when there is no file, or it cannot be read.
    static UiSettings load(const QString &file);
    // What a version without session layouts had in that file for every list. It stays there.
    static SessionLook oldSessionLook(const QString &file);
    // Keeps what else the file holds, such as the settings of a newer version.
    bool save(const QString &file, QString *error = nullptr) const;

    bool operator==(const UiSettings &) const = default;
};

} // namespace highraven
