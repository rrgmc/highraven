#pragma once

#include "ui/data/SessionLayouts.h"

#include <QDialog>
#include <QStringList>

#include <functional>
#include <utility>
#include <vector>

class QBoxLayout;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QVBoxLayout;

namespace highraven
{

class Card;
class CardForm;
class LayoutPreview;
class PillLooks;

// "Session Layouts": the layouts, the choices of the one that is selected, and a preview of it,
// which follows each choice. It changes a copy of them, which counts with OK alone.
class SessionLayoutsDialog : public QDialog
{
    Q_OBJECT

public:
    // `lists`: what each session list has chosen, as SessionLayouts::chosenByLists() gives it. The
    // pills of the preview look as in `looks`.
    SessionLayoutsDialog(const SessionLayoutSet &set, const QString &selected,
                         const PillLooks &looks, const QStringList &lists, QWidget *parent);

    const SessionLayoutSet &set() const { return m_set; }
    QString selected() const;

    // Opens it, and with OK changes the layouts of every list. Gives the ID of the selected one
    // when it was made there, for the list that asked, and else nothing. While it is open already,
    // it only comes to the front.
    static QString edit(SessionLayouts &layouts, const PillLooks &looks, const QString &selected,
                        QWidget *parent);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    QBoxLayout *makeList(); // with its commands
    Card *makeBuiltInNote();
    QWidget *makeChoices();
    // A card under its heading, for the next choices.
    void addGroup(const QString &heading);
    // A choice: a switch, or a box that names its values.
    void addSwitch(const QString &text, const QString &name, const QString &toolTip,
                   bool SessionLook::*choice);
    template <typename Choice>
    QComboBox *makeBox(const QString &name, Choice SessionLook::*choice,
                       const std::vector<std::pair<QString, Choice>> &values);
    template <typename Choice>
    QComboBox *addBox(const QString &title, const QString &name, Choice SessionLook::*choice,
                      const std::vector<std::pair<QString, Choice>> &values);
    void addBranches(); // whose "At most" has a number
    // A field that does nothing unless `hasEffect` is disabled, with its label.
    void onlyWhen(QWidget *field, QLabel *label,
                  std::function<bool(const SessionLook &)> hasEffect);

    void change(const std::function<void(SessionLook &)> &how);
    void add();
    void duplicate();
    void remove();

    QString titleOf(const SessionLayout &layout) const; // in the list
    void showList(const QString &selected);
    void showSelected();
    void showUse();
    void showLook(const SessionLook &look); // in the preview, and which choices have an effect

    SessionLayoutSet m_set;
    const QStringList m_lists;
    QListWidget *m_list = nullptr;
    QPushButton *m_delete = nullptr;
    QPushButton *m_makeDefault = nullptr;
    QLabel *m_use = nullptr;
    Card *m_builtIn = nullptr;
    QLabel *m_builtInText = nullptr;
    QWidget *m_choices = nullptr;
    QVBoxLayout *m_groups = nullptr;
    CardForm *m_form = nullptr; // of the group that is being filled
    QLineEdit *m_name = nullptr;
    LayoutPreview *m_preview = nullptr;
    std::vector<std::function<void(const SessionLook &)>> m_fields;  // each shows its choice
    std::vector<std::function<void(const SessionLook &)>> m_effects; // each enables a choice or not
    bool m_isShowing = false; // what the fields say now is not from the user
};

} // namespace highraven
