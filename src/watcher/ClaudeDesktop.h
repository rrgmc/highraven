#pragma once

#include "watcher/Agent.h"

#include <QByteArray>
#include <QString>
#include <QStringList>

#include <optional>

namespace highraven
{

// The files that Claude's desktop app keeps of its sessions (docs/claude-code.md, "When the desktop
// app had a session in front"). They are the app's: nothing here writes to its folders.

// The app's link to a session, by the app's own ID of it: "local_…". Empty for any other ID.
QString claudeAppLink(const QString &appSession);

// The folders in which the app, or another copy of it, has its data folder. One file for each
// system.
QStringList claudeAppPlaces();

// The files of the session with that link, in every data folder in `places`. Only looks for their
// name: a file is half a megabyte, and there are hundreds.
QStringList claudeAppFiles(const QStringList &places, const QString &link);

std::optional<Agent::Selection> claudeSelectionIn(const QByteArray &text);

} // namespace highraven
