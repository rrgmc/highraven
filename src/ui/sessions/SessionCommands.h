#pragma once

#include "ui/data/CollectorData.h"
#include "ui/data/SessionListModel.h"
#include "ui/sessions/OpenPlan.h"

#include <QCoreApplication>
#include <QUrl>

#include <vector>

class QMenu;
class QWidget;

namespace highraven
{

// What the user can do to sessions, for the menus of the list and of the details window.
class SessionCommands
{
    Q_DECLARE_TR_FUNCTIONS(SessionCommands)

public:
    // Everything here needs the collector, so without it the commands are disabled.
    // Hide and Unhide: what the user reads for the archive.
    static void addArchive(QMenu *menu, CollectorData &data, const QList<SessionPointer> &sessions);
    static QString hideText();
    static QString unhideText();
    static QString hideToolTip(bool hides); // or brings back
    // "Set Aside" for those that need me, and "Take Back" for those that I set aside. Adds nothing
    // for the others.
    static void addAside(QMenu *menu, CollectorData &data, const QList<SessionPointer> &sessions);
    static QString asideText();
    static QString takeBackText();
    static QString asideToolTip(bool isSetAside);
    // Whether it can be set aside: it needs me.
    static bool canSetAside(const Session &session);
    // "Attention", a menu of the levels that the collector has, with "Note..." under them, and
    // then its switches as commands of their own (docs/protocol.md, "Attention"). A tick is what
    // all of these sessions have. Adds nothing before the levels are loaded.
    static void addAttention(QMenu *menu, CollectorData &data,
                             const QList<SessionPointer> &sessions);
    // The levels and "Note...", and the switches, without a menu around them.
    static void addLevels(QMenu *menu, CollectorData &data, const QList<SessionPointer> &sessions);
    static void addSwitches(QMenu *menu, CollectorData &data,
                            const QList<SessionPointer> &sessions);
    static QString attentionText();
    // "Rename...", for one session, and "Restore Original Title" for those that I renamed. Only
    // High Raven shows such a title (docs/design.md, "Renaming a session").
    static void addTitle(QMenu *menu, CollectorData &data, const QList<SessionPointer> &sessions);
    static void addCategory(QMenu *menu, CollectorData &data,
                            const QList<SessionPointer> &sessions);
    static void addProjectCategory(QMenu *menu, CollectorData &data, const QString &project);
    // "Customize Pills...", which begins with these (docs/pills.md): fields that have a pill, of a
    // session or a group. Adds nothing before the looks are loaded.
    static void addLooks(QMenu *menu, CollectorData &data, const std::vector<SessionField> &fields);
    // "Group Color", for the row of this group in every session list.
    static void addGroupColor(QMenu *menu, CollectorData &data, GroupLevel level,
                              const QString &value);
    // What the heading of a group offers in every panel: the page and the default
    // category of a project, the look of its pill, and its color.
    static void addGroup(QMenu *menu, CollectorData &data, const SessionRow &group);
    // "Open in Claude", where the session's question can be answered, once with the custom link and
    // once with the default one when the account has a template, its page here or in the
    // browser, and "Show the Terminal". Adds nothing for a session that cannot be opened from this
    // computer.
    static void addOpen(QMenu *menu, CollectorData &data, const Session &session);
    // For a middle click on a row: opens the agent's app, with the custom or the default link as
    // the settings say, else shows the session's terminal, and
    // never the browser in place of them. With Shift it opens the page in the browser. False when
    // there was nothing to open.
    static bool openAtMiddleClick(CollectorData &data, const QString &session,
                                  Qt::KeyboardModifiers modifiers);
    static OpenPlan openPlan(CollectorData &data, const Session &session);
    // "Open in Claude", for where there is little room.
    static QString openShortText(const Session &session);
    // The same, with the account when there are several.
    static QString openText(CollectorData &data, const Session &session);
    // For the custom link, where the default one is beside it (OpenPlan::defaultLink) and has
    // openText().
    static QString openCustomText(CollectorData &data, const Session &session);
    static QString openPageText();
    // For the page in a tab of the main window, where the program has that
    // (CollectorData::showsPages()).
    static QString openHereText();
    static bool canOpenHere(const CollectorData &data, const Session &session);
    static QString terminalText();
    // One of the session's links: its app, or its page in the browser.
    static void openLink(CollectorData &data, const QString &session, const QString &link);

    // The home page of a repository that a session works in or linked a pull request of.
    struct RepositoryPage {
        QString repo; // "github.com/example/shop"
        QUrl url;     // "https://github.com/example/shop"
    };
    // Those of the session's repositories whose page can be known, the most recently touched first.
    static QList<RepositoryPage> repositoryPages(const Session &session);
    // The home page of a project, by what its sessions say of their repositories: none without a
    // remote, and several when two hosts have one of that name.
    static QList<RepositoryPage> projectPages(const CollectorData &data, const QString &project);
    // "Open shop on GitHub", for each of those: of a session's project, or of a group's.
    static void addProjectPages(QMenu *menu, const CollectorData &data, const Session &session);
    static void addProjectPages(QMenu *menu, const CollectorData &data, const QString &project);
    // One menu for the links whose number varies: the pull requests, then the repositories. Nothing
    // when there are none.
    static void addLinks(QMenu *menu, const Session &session);
    // The window for the names of the accounts. The categories are made and changed in the
    // collector's own settings (dialogs/CategoriesDialog.h).
    static void manageAccounts(CollectorData &data, QWidget *parent);
    // The window for the looks of all pills, which begins with these.
    static void customizePills(CollectorData &data, QWidget *parent,
                               const std::vector<SessionField> &fields = {});
};

} // namespace highraven
