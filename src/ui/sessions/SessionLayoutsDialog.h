#pragma once

#include "ui/data/SessionLayouts.h"

#include <QDialog>

#include <functional>
#include <vector>

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QVBoxLayout;

namespace highraven
{

class CardForm;

// "Session Layouts": the layouts, and the choices of the one that is selected. It changes a copy of
// them, which counts with OK alone.
class SessionLayoutsDialog : public QDialog
{
    Q_OBJECT

public:
    SessionLayoutsDialog(const SessionLayoutSet &set, const QString &selected, QWidget *parent);

    const SessionLayoutSet &set() const { return m_set; }
    QString selected() const;

    // Opens it, and with OK changes the layouts of every list. Gives the ID of the selected one
    // when it was made there, for the list that asked, and else nothing.
    static QString edit(SessionLayouts &layouts, const QString &selected, QWidget *parent);

private:
    void addCommands(QVBoxLayout *column);
    void addChoices();
    // A choice: a switch, or a box that names its values.
    void addSwitch(const QString &text, const QString &name, const QString &toolTip,
                   bool SessionLook::*choice);
    template <typename Choice>
    QComboBox *addBox(const QString &title, const QString &name, Choice SessionLook::*choice,
                      const std::vector<std::pair<QString, Choice>> &values);
    void addMostRepositories(QComboBox *choice); // the number of its "At most"
    void change(const std::function<void(SessionLook &)> &how);

    QString titleOf(const SessionLayout &layout) const; // in the list
    void showList(const QString &selected);
    void showSelected();

    SessionLayoutSet m_set;
    QListWidget *m_list = nullptr;
    QPushButton *m_delete = nullptr;
    QPushButton *m_makeDefault = nullptr;
    QLabel *m_note = nullptr;
    QLineEdit *m_name = nullptr;
    CardForm *m_form = nullptr;
    std::vector<std::function<void(const SessionLook &)>> m_fields; // each shows its choice
    bool m_isShowing = false; // what the fields say now is not from the user
};

} // namespace highraven
