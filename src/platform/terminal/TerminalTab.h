#pragma once

#include <QString>
#include <QStringList>

#include <optional>

namespace highraven
{

// Which of a window's tabs shows a terminal with this title, by the names of the tabs.
// `otherTitles` are those of the other terminals in the window. Nothing when it is not sure: no tab
// has the title, as one that was renamed or that shows another of its panes; or several tabs or
// terminals have it.
//
// Signs in front of the text do not count. An agent changes them all the time to show that it
// works, so the title and the tab's name can have different ones.
std::optional<qsizetype> tabOfTitle(const QString &title, const QStringList &otherTitles,
                                    const QStringList &tabs);

} // namespace highraven
