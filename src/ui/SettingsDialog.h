#pragma once

#include "ui/UiSettings.h"

#include <QDialog>

#include <functional>
#include <optional>

class QCheckBox;
class QKeySequenceEdit;
class QLabel;

namespace highraven
{

// "Settings…": those of the whole app. A panel has its own.
class SettingsDialog : public QDialog
{
    Q_OBJECT

public:
    // Uses the settings from now on, and gives what went wrong, or an empty text.
    using Apply = std::function<QString(const UiSettings &, bool startAtSignIn)>;

    // `startAtSignIn`: empty for a copy that stays off the logon entries.
    // `hasTray`: whether this desktop shows tray icons.
    SettingsDialog(const UiSettings &settings, std::optional<bool> startAtSignIn, bool hasTray,
                   Apply apply, QWidget *parent);

private:
    void save();

    const Apply m_apply;
    QCheckBox *m_close = nullptr;
    QCheckBox *m_minimise = nullptr;
    QCheckBox *m_startAtSignIn = nullptr;
    QKeySequenceEdit *m_key = nullptr;
    QLabel *m_problem = nullptr;
};

} // namespace highraven
