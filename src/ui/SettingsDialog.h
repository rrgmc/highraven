#pragma once

#include "dialogs/PagedDialog.h"
#include "ui/UiSettings.h"

#include <functional>
#include <optional>

class QCheckBox;
class QComboBox;
class QKeySequenceEdit;
class QLabel;
class QSpinBox;

namespace mirante
{
class ColorChooser;
} // namespace mirante

namespace highraven
{

class AppLinksPage;
class CollectorData;
class Notices;
class SettingsCard;
class SettingsPage;

// "Settings…": those of the whole app, and its notifications. A panel has its own.
class SettingsDialog : public PagedDialog
{
    Q_OBJECT

public:
    // Uses the settings from now on, and gives what went wrong, or an empty text.
    using Apply = std::function<QString(const UiSettings &, bool startAtSignIn)>;

    // What there is to set besides the settings themselves. What is left out has no place in the
    // window.
    struct Parts {
        std::optional<bool> startAtSignIn = {}; // empty for a copy that stays off the logon entries
        bool hasTray = true;                    // whether this desktop shows tray icons
        Notices *notices = nullptr;
        // The session lists, the accounts and the machines; the pages of sessions, if it shows any.
        CollectorData *data = nullptr;
        bool hasDock = false; // whether the icon can have numbers; needs `data`
        // Opens the collector's page of what is worth a notification; false when it does not run.
        std::function<bool()> openNoticeRules = {};
    };

    SettingsDialog(const UiSettings &settings, const Parts &parts, Apply apply,
                   QWidget *parent = nullptr);

protected:
    QString apply() override;

private:
    void addGeneral(const UiSettings &settings, const Parts &parts);
    void addAppearance(const UiSettings &settings, const Parts &parts);
    void addSessionLists(SettingsPage &page);
    void addDockCount(SettingsCard &card, DockCount DockCounts::*which, const QString &name,
                      const QString &text);
    void addNotifications(const Parts &parts);
    void addSounds(SettingsPage &page);
    void addMachines(SettingsPage &page);
    void addOpening();
    // The machines that are chosen, empty for all.
    QStringList machines() const;

    Notices *const m_notices;
    CollectorData *const m_data;
    const Apply m_apply;
    DockCounts m_dock;
    PageLimits m_pages;
    bool m_isWorkAnimated;
    LinkTemplates m_linkTemplates;
    bool m_isMiddleClickCustom;
    AppLinksPage *m_appLinks = nullptr; // null without its page
    QCheckBox *m_middleClick = nullptr;
    QComboBox *m_highlight = nullptr; // null without the session lists
    QComboBox *m_spacing = nullptr;
    QCheckBox *m_stripes = nullptr;
    QCheckBox *m_edges = nullptr;
    QCheckBox *m_animatesWork = nullptr;
    QComboBox *m_keepInTray = nullptr;
    QCheckBox *m_startAtSignIn = nullptr;
    QKeySequenceEdit *m_key = nullptr;
    QKeySequenceEdit *m_nextKey = nullptr;
    QCheckBox *m_confirmCloseTab = nullptr;
    mirante::ColorChooser *m_windowColor = nullptr;
    QCheckBox *m_checkForUpdates = nullptr;
    QCheckBox *m_notify = nullptr;
    QCheckBox *m_onlyInUse = nullptr;
    // The choices for the sounds, by what the notifications tell of.
    struct SoundChoices {
        QComboBox *questions = nullptr;
        QComboBox *failures = nullptr;
        QComboBox *others = nullptr;
    } m_sounds;
    QWidget *m_soundCard = nullptr;
    QComboBox *m_whichMachines = nullptr;
    QList<QCheckBox *> m_machines;
    QSpinBox *m_pagesLoaded = nullptr; // null without pages
    QSpinBox *m_unloadPagesAfter = nullptr;
};

} // namespace highraven
