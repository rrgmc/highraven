#pragma once

#include <QDialog>

#include <functional>

class QAction;
class QLabel;
class QListWidget;
class QToolBar;

namespace highraven
{

class LayoutPreview;
class PillLooks;
class SessionLayouts;
struct SessionLayout;

// "Session Layouts": the layouts there are, their commands, and a preview of the one that is
// selected. Adding and changing one is in a dialog of its own (SessionLayoutDialog). Each command
// counts at once, in every list.
class SessionLayoutsDialog : public QDialog
{
    Q_OBJECT

public:
    // The pills of the preview look as in `looks`, which has to outlive the dialog.
    SessionLayoutsDialog(SessionLayouts &layouts, const QString &selected, const PillLooks &looks,
                         QWidget *parent);

    QString selected() const;
    // In place of the question before a layout is deleted or reset, for tests.
    void setConfirm(std::function<bool(const QString &name)> confirm);

    // Opens it. Gives the ID of the selected one when it was made there, for the list that asked,
    // and else nothing. While it is open already, it only comes to the front.
    static QString edit(SessionLayouts &layouts, const PillLooks &looks, const QString &selected,
                        QWidget *parent);
    // Opens only the dialog of the one with this ID, without the others. OK changes it.
    static void editOne(SessionLayouts &layouts, const PillLooks &looks, const QString &id,
                        QWidget *parent);

private:
    QToolBar *makeCommands();
    void add();
    void editSelected();
    void duplicate();
    void remove();
    void reset(); // a built-in one that was changed
    void makeDefault();
    // Asks before deleting or resetting a layout, unless m_confirm answers.
    bool confirm(const QString &title, const QString &question, const QString &effect,
                 const QString &yes, const QString &name);

    const SessionLayout *current() const;
    void showList(const QString &selected);
    void showSelected();

    SessionLayouts &m_layouts;
    const PillLooks &m_looks;
    std::function<bool(const QString &name)> m_confirm;
    QListWidget *m_list = nullptr;
    QAction *m_edit = nullptr;
    QAction *m_delete = nullptr;
    QAction *m_reset = nullptr;
    QAction *m_makeDefault = nullptr;
    QLabel *m_use = nullptr;
    LayoutPreview *m_preview = nullptr;
};

} // namespace highraven
