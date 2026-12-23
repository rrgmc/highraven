#pragma once

#include "dialogs/PagedDialog.h"
#include "ui/UiSettings.h"

#include <functional>
#include <optional>

class QCheckBox;
class QKeySequenceEdit;
class QLineEdit;

namespace highraven
{

class Notices;

// "Settings…": those of the whole app, and its notifications. A panel has its own.
class SettingsDialog : public PagedDialog
{
    Q_OBJECT

public:
    // Uses the settings from now on, and gives what went wrong, or an empty text.
    using Apply = std::function<QString(const UiSettings &, bool startAtSignIn)>;

    // `startAtSignIn`: empty for a copy that stays off the logon entries.
    // `hasTray`: whether this desktop shows tray icons.
    // `notices` may be null: then there is nothing to set about them.
    SettingsDialog(const UiSettings &settings, std::optional<bool> startAtSignIn, bool hasTray,
                   Notices *notices, Apply apply, QWidget *parent);

protected:
    QString apply() override;

private:
    void addGeneral(const UiSettings &settings, std::optional<bool> startAtSignIn, bool hasTray);
    void addNotifications();

    Notices *const m_notices;
    const Apply m_apply;
    QCheckBox *m_close = nullptr;
    QCheckBox *m_minimise = nullptr;
    QCheckBox *m_startAtSignIn = nullptr;
    QKeySequenceEdit *m_key = nullptr;
    QCheckBox *m_stateAsCircle = nullptr;
    QCheckBox *m_statusAsSquare = nullptr;
    QCheckBox *m_notify = nullptr;
    QCheckBox *m_onlyInUse = nullptr;
    QLineEdit *m_machines = nullptr;
};

} // namespace highraven
