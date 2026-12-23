#pragma once

#include <QList>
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

// The tabs that consoles were seen in, in a file, as each search is a program of its own. A tab
// keeps its ID while it is open, also when it is renamed or shows another of its panes.
class TabMemory
{
public:
    // Empty when there is no file, or it cannot be read.
    static TabMemory load(const QString &file);
    // Keeps the last ones, and changes nothing when nothing is new.
    bool save(const QString &file) const;

    QString tabOf(const QString &console) const;
    void remember(const QString &console, const QString &tab);

private:
    struct Seen {
        QString console;
        QString tab;
    };
    QList<Seen> m_seen; // the newest last
    bool m_isNew = false;
};

// An ID is empty when it could not be found out. Then nothing is remembered.
struct TitledConsole {
    QString id;
    QString title;
};
struct NamedTab {
    QString id;
    QString name;
};

// Which tab shows `console`: by the titles, else the one where they told it before. `others` are
// the other consoles of the window, or nothing when they are not all known: then the titles say
// nothing. What the titles tell of any of them goes into `memory`.
std::optional<qsizetype> findTab(const TitledConsole &console,
                                 const std::optional<QList<TitledConsole>> &others,
                                 const QList<NamedTab> &tabs, TabMemory &memory);

} // namespace highraven
