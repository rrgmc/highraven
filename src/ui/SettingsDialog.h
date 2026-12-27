#pragma once

#include "dialogs/PagedDialog.h"
#include "ui/UiSettings.h"

#include <functional>
#include <optional>

class QCheckBox;
class QComboBox;
class QFormLayout;
class QKeySequenceEdit;
class QLabel;
class QLineEdit;
class QSpinBox;

namespace highraven
{

class AppLinksPage;
class CollectorData;
class ColorChooser;
class Notices;
class SessionLayouts;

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
    // `inDock`: the sessions to choose from for the numbers on the icon in the Dock; null where
    // there is no Dock, and then their page is left out.
    // `hasPages`: whether sessions can have their page in a tab here.
    SettingsDialog(const UiSettings &settings, std::optional<bool> startAtSignIn, bool hasTray,
                   Notices *notices, const CollectorData *inDock, bool hasPages, Apply apply,
                   QWidget *parent);

    // Adds the page that says what each account's links to its app open. Before it shows.
    void addAppLinks(CollectorData &collector);
    // Adds the page for the rows of all session lists. Before it shows.
    void addSessionLists(SessionLayouts &layouts);

protected:
    QString apply() override;

private:
    void addGeneral(const UiSettings &settings, std::optional<bool> startAtSignIn, bool hasTray);
    void addNotifications();
    void addPages();
    void addDock(const CollectorData &board);
    void addDockCount(QFormLayout *form, const CollectorData &board, DockCount DockCounts::*which,
                      const QString &name, const QString &text);

    Notices *const m_notices;
    const Apply m_apply;
    DockCounts m_dock;
    PageLimits m_pages;
    LinkTemplates m_linkTemplates;
    bool m_isMiddleClickCustom;
    AppLinksPage *m_appLinks = nullptr; // null without its page
    QCheckBox *m_middleClick = nullptr;
    SessionLayouts *m_layouts = nullptr; // null without their page
    QComboBox *m_highlight = nullptr;
    QComboBox *m_spacing = nullptr;
    QCheckBox *m_stripes = nullptr;
    QCheckBox *m_close = nullptr;
    QCheckBox *m_minimize = nullptr;
    QCheckBox *m_startAtSignIn = nullptr;
    QKeySequenceEdit *m_key = nullptr;
    QKeySequenceEdit *m_nextKey = nullptr;
    QCheckBox *m_confirmCloseTab = nullptr;
    ColorChooser *m_windowColor = nullptr;
    QCheckBox *m_checkForUpdates = nullptr;
    QCheckBox *m_notify = nullptr;
    QCheckBox *m_onlyInUse = nullptr;
    QLineEdit *m_machines = nullptr;
    QSpinBox *m_pagesLoaded = nullptr; // null without pages
    QSpinBox *m_unloadPagesAfter = nullptr;
};

} // namespace highraven
