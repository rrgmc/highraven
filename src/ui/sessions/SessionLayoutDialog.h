#pragma once

#include "ui/data/SessionLook.h"

#include <QDialog>

#include <utility>
#include <vector>

class QComboBox;
class QFormLayout;
class QLabel;
class QLineEdit;

namespace mirante
{
class SwitchBox;
} // namespace mirante

namespace highraven
{

class LayoutPreview;
class PillLooks;
struct SessionLayout;

// Changes one layout, new or not: its name and every choice, on one page beside a preview that is
// always in sight and follows each of them. What it says counts only when the caller takes it,
// after OK.
class SessionLayoutDialog : public QDialog
{
    Q_OBJECT

public:
    // `panels`: how many use it. The pills of the preview look as in `looks`, and its rows as in
    // `rows`.
    SessionLayoutDialog(const SessionLayout &layout, const PillLooks &looks, const RowsLook &rows,
                        int panels, QWidget *parent);

    QString layoutName() const; // never empty after OK
    const SessionLook &look() const { return m_look; }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    QWidget *makeChoices(); // which scrolls where the window is too low
    // A card under its heading, for the next choices.
    void addGroup(const QString &heading);
    QLabel *makeName(const QString &text); // of a choice, all as wide
    // A choice: a switch, or a box that names its values.
    mirante::SwitchBox *addSwitch(const QString &text, const QString &name,
                                  bool SessionLook::*choice);
    template <typename Choice>
    QComboBox *addBox(const QString &title, const QString &name, Choice SessionLook::*choice,
                      const std::vector<std::pair<QString, Choice>> &values);
    void addPills(); // a row of buttons for each, in columns
    void showLook(); // in the preview, and which choices have an effect

    SessionLook m_look;
    QLineEdit *m_name = nullptr;
    QWidget *m_page = nullptr;     // with the choices
    QFormLayout *m_form = nullptr; // of the group that is being filled
    std::vector<QLabel *> m_names;
    // Only for a look with a bar.
    mirante::SwitchBox *m_withoutText = nullptr;
    mirante::SwitchBox *m_wideBars = nullptr;
    LayoutPreview *m_preview = nullptr;
};

} // namespace highraven
