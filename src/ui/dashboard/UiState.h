#pragma once

#include "platform/gui/WindowPlacement.h"

#include <QJsonObject>
#include <QString>
#include <QStringList>

#include <optional>

namespace highraven
{

// What the windows look like, which is not part of any dashboard: the open tabs, the dashboards in
// windows of their own, the current one, and where each window is, for each monitor setup. One JSON
// file. Losing it loses nothing but that.
class UiState
{
public:
    explicit UiState(const QString &file);

    // False when there is none yet, or it cannot be read.
    bool load();
    bool save(QString *error = nullptr) const;

    QStringList open;                 // as tabs of the main window
    QStringList detached;             // in windows of their own
    QString current;                  // of the tabs
    bool toolbar = true;              // the row of the search and the commands, in every window
    bool foldsBranches = false;       // in every session list
    bool foldsSummaries = false;      // the same
    bool hidesTitleBars = false;      // of every panel
    bool showsHiddenTitleBars = true; // while a layout is being edited
    QStringList onTop;                // the windows that stay above the other programs, by name

    // Where a window was with this monitor setup, or else with the last one it was saved for.
    std::optional<WindowPlace> place(const QString &window, const QString &setup) const;
    void setPlace(const QString &window, const QString &setup, const WindowPlace &place);
    void forget(const QString &window);

private:
    QString m_file;
    QJsonObject m_windows; // by window, then by setup
    QJsonObject m_extra;
};

} // namespace highraven
