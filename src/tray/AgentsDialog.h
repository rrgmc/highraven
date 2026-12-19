#pragma once

#include "platform/core/AppPaths.h"
#include "reporter/AgentSetup.h"
#include "reporter/Aside.h"

#include <QDialog>

#include <optional>

class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;

namespace highraven
{

// "Coding Agents…": the agents' config folders, one for each account, and our hooks and the skill
// in each. Nothing is written before the user presses a button for that folder.
class AgentsDialog : public QDialog
{
    Q_OBJECT

public:
    // `home` is where the folders are looked for.
    AgentsDialog(const AppPaths &paths, const QString &home, QWidget *parent = nullptr);

    // One that is elsewhere, of the agent that it looks like most. It becomes the current one.
    void addFolder(const QString &folder);

private:
    void refresh(const std::optional<AgentFolder> &choose = {});
    const AgentAccount *current() const;
    void showCurrent();
    void update();
    void choose();
    void setUp();
    void clear();
    // Runs `work` outside the event loop, then shows what is there now and what it says.
    void change(const QString &busy, const QString &doneText,
                const std::function<bool(const AppPaths &, QString *)> &work);
    void say(const QString &text);

    AppPaths m_paths;
    QString m_home;
    QList<AgentFolder> m_added;
    QList<AgentAccount> m_folders;
    bool m_isBusy = false;

    QTreeWidget *m_list = nullptr;
    QLabel *m_hint = nullptr;
    QLineEdit *m_account = nullptr;
    QCheckBox *m_skill = nullptr;
    QPushButton *m_setUp = nullptr;
    QPushButton *m_remove = nullptr;
    QPushButton *m_add = nullptr;
    QLabel *m_result = nullptr;
    Aside m_aside; // last, so that no answer comes to what is gone
};

} // namespace highraven
