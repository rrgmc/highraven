#pragma once

#include "ui/data/SessionLook.h"

#include <QDialog>

#include <functional>
#include <utility>
#include <vector>

class QComboBox;
class QFormLayout;
class QLineEdit;
class QTabWidget;

namespace highraven
{

class LayoutPreview;
class PillLooks;
struct SessionLayout;

// Changes one layout, new or not: its name and every choice, in a few tabs over a preview that is
// always in sight and follows each of them. What it says counts only when the caller takes it,
// after OK.
class SessionLayoutDialog : public QDialog
{
    Q_OBJECT

public:
    // `panels`: how many use it. The pills of the preview look as in `looks`.
    SessionLayoutDialog(const SessionLayout &layout, const PillLooks &looks, int panels,
                        QWidget *parent);

    QString layoutName() const; // never empty after OK
    const SessionLook &look() const { return m_look; }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    QTabWidget *makeChoices(); // with two groups side by side in each tab
    // A card under its heading, for the next choices.
    void addGroup(const QString &heading);
    // A choice: a switch, or a box that names its values.
    QWidget *addSwitch(const QString &text, const QString &name, const QString &toolTip,
                       bool SessionLook::*choice);
    template <typename Choice>
    QComboBox *makeBox(const QString &name, Choice SessionLook::*choice,
                       const std::vector<std::pair<QString, Choice>> &values);
    template <typename Choice>
    QComboBox *addBox(const QString &title, const QString &name, Choice SessionLook::*choice,
                      const std::vector<std::pair<QString, Choice>> &values);
    void addBranches(); // whose "At most" has a number
    // A field that does nothing unless `hasEffect` is disabled.
    void onlyWhen(QWidget *field, std::function<bool(const SessionLook &)> hasEffect);

    void showLook(); // in the preview, and which choices have an effect

    SessionLook m_look;
    QLineEdit *m_name = nullptr;
    QWidget *m_page = nullptr;     // the tab that is being filled
    QFormLayout *m_form = nullptr; // of the group that is being filled
    LayoutPreview *m_preview = nullptr;
    std::vector<std::function<void()>> m_effects; // each enables a choice or not
};

} // namespace highraven
