#include "ui/SettingsDialog.h"

#include "dialogs/ColorChooser.h"
#include "dialogs/DialogParts.h"
#include "dialogs/FrameColor.h"
#include "notices/Notices.h"
#include "platform/gui/Desktop.h"
#include "secure/ShownName.h"
#include "ui/AppLinksPage.h"
#include "ui/data/SessionLayouts.h"
#include "ui/data/Texts.h"
#include "ui/sessions/FilterDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>

#include <chrono>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

QString joined(const QStringList &names)
{
    return names.join(u", "_s);
}

QStringList separated(const QString &text)
{
    QStringList names;
    const QStringList parts = text.split(u',');
    for (const QString &part : parts) {
        if (!part.trimmed().isEmpty())
            names.append(toShownName(part));
    }
    return names;
}

} // namespace

SettingsDialog::SettingsDialog(const UiSettings &settings, std::optional<bool> startAtSignIn,
                               bool hasTray, Notices *notices, const CollectorData *inDock,
                               bool hasPages, Apply apply, QWidget *parent)
    : PagedDialog(parent),
      m_notices(notices),
      m_apply(std::move(apply)),
      m_dock(settings.dock),
      m_pages(settings.pages),
      m_linkTemplates(settings.linkTemplates),
      m_isMiddleClickCustom(settings.middleClickCustom)
{
    setObjectName(u"settingsDialog"_s);
    setWindowTitle(tr("Settings"));
    addGeneral(settings, startAtSignIn, hasTray);
    if (notices)
        addNotifications();
    if (inDock)
        addDock(*inDock);
    if (hasPages)
        addPages();
    resize(560, 340);
}

void SettingsDialog::addGeneral(const UiSettings &settings, std::optional<bool> startAtSignIn,
                                bool hasTray)
{
    const bool isMac = desktop::macLook();
    QFormLayout *form = addForm(u"general"_s, tr("General"));
    QWidget *page = form->parentWidget();

    m_close = new QCheckBox(isMac ? tr("&Closing the window keeps High Raven in the menu bar")
                                  : tr("&Closing the window keeps High Raven in the "
                                       "notification area"),
                            page);
    m_close->setObjectName(u"closeToTray"_s);
    m_close->setChecked(settings.closeToTray);
    m_close->setToolTip(tr("Notifications show only while High Raven runs."));
    m_minimize = new QCheckBox(isMac ? tr("&Minimizing the window moves it to the menu bar")
                                     : tr("&Minimizing the window moves it to the "
                                          "notification area"),
                               page);
    m_minimize->setObjectName(u"minimizeToTray"_s);
    m_minimize->setChecked(settings.minimizeToTray);
    m_close->setEnabled(hasTray);
    m_minimize->setEnabled(hasTray);

    m_startAtSignIn = new QCheckBox(tr("Start High Raven when I &sign in"), page);
    m_startAtSignIn->setObjectName(u"startAtSignIn"_s);
    m_startAtSignIn->setChecked(startAtSignIn.value_or(false));
    m_startAtSignIn->setEnabled(startAtSignIn.has_value());
    m_startAtSignIn->setToolTip(
        isMac ? tr("Starts hidden in the menu bar when one of the options above is on.")
              : tr("Starts hidden in the notification area when one of the options above is on."));

    m_key = new QKeySequenceEdit(settings.globalKey, page);
    m_key->setObjectName(u"globalKey"_s);
    m_key->setMaximumSequenceLength(1);
    m_key->setClearButtonEnabled(true);
    m_nextKey = new QKeySequenceEdit(settings.nextKey, page);
    m_nextKey->setObjectName(u"nextKey"_s);
    m_nextKey->setMaximumSequenceLength(1);
    m_nextKey->setClearButtonEnabled(true);
    m_nextKey->setToolTip(tr("The one that has waited longest comes first, and each press goes to "
                             "the next. It opens where a middle click on it does, or else in its "
                             "details window."));
    QLabel *about = dialogs::makeText(
        page, u"aboutKey"_s,
        isMac ? tr("They work in every program, and need Command, Option or Control.")
              : tr("They work in every program, and need Ctrl, Alt or Win."));
    about->setForegroundRole(QPalette::PlaceholderText);

    form->addRow(m_close);
    form->addRow(m_minimize);
    if (!hasTray) {
        form->addRow(
            dialogs::makeText(page, u"noTray"_s, tr("This desktop has no place for the icon.")));
    }
    form->addRow(m_startAtSignIn);
    form->addRow(tr("&Key that shows or hides High Raven:"), m_key);
    form->addRow(tr("Key for the &next session that needs you:"), m_nextKey);
    form->addRow(about);

    m_windowColor = new ColorChooser(framecolor::presets(), tr("Window color"), page);
    m_windowColor->setObjectName(u"windowColor"_s);
    m_windowColor->setColor(settings.windowColor.isValid() ? settings.windowColor.name()
                                                           : QString());
    m_windowColor->setToolTip(tr("Of the title bar, the toolbar, the row of the dashboards' tabs "
                                 "and the gaps between the panels, in every window of High Raven "
                                 "on this computer."));
    form->addRow(tr("Window color:"), m_windowColor);

    m_confirmCloseTab = new QCheckBox(tr("Ask &before a dashboard's tab closes"), page);
    m_confirmCloseTab->setObjectName(u"confirmCloseTab"_s);
    m_confirmCloseTab->setChecked(settings.confirmCloseTab);
    form->addRow(m_confirmCloseTab);

    m_checkForUpdates = new QCheckBox(tr("Check for &updates once a day"), page);
    m_checkForUpdates->setObjectName(u"checkForUpdates"_s);
    m_checkForUpdates->setChecked(settings.checkForUpdates);
    m_checkForUpdates->setToolTip(tr("Asks GitHub for the latest version, and tells you when it is "
                                     "newer. It sends only the version that you have."));
    form->addRow(m_checkForUpdates);
}

void SettingsDialog::addNotifications()
{
    QFormLayout *form =
        addForm(u"notifications"_s, tr("Notifications"),
                tr("High Raven shows them while it runs, also when its window is hidden. What is "
                   "worth one is decided by the collector, in its own settings."));
    QWidget *page = form->parentWidget();
    m_notify = new QCheckBox(tr("Show &notifications on this computer"), page);
    m_notify->setObjectName(u"notify"_s);
    m_notify->setChecked(m_notices->canShow() && m_notices->isOn());
    m_notify->setEnabled(m_notices->canShow());
    form->addRow(m_notify);
    const auto tell = [form, page](const QString &name, const QString &text) {
        form->addRow(dialogs::makeText(page, name, text));
    };
    if (!m_notices->canShow()) {
        const QString why = m_notices->whyNone();
        tell(u"whyNone"_s, why.isEmpty() ? tr("This copy shows none.")
                                         : tr("This copy shows none: %1.").arg(why));
    } else if (m_notices->system() == Notifier::Setting::Off) {
        tell(u"offInSystem"_s, tr("They are turned off in the system's settings."));
    } else if (const QString error = m_notices->lastError(); !error.isEmpty()) {
        tell(u"lastError"_s, tr("The last one did not show: %1").arg(error));
    }
    m_onlyInUse = new QCheckBox(tr("Only &when I use this computer"), page);
    m_onlyInUse->setObjectName(u"onlyInUse"_s);
    m_onlyInUse->setToolTip(tr("While you use another computer, that one shows them."));
    m_onlyInUse->setChecked(m_notices->isOnlyInUse());
    form->addRow(m_onlyInUse);
    m_machines = new QLineEdit(joined(m_notices->machines()), page);
    m_machines->setObjectName(u"machines"_s);
    m_machines->setPlaceholderText(tr("all machines"));
    m_machines->setToolTip(tr("The names of the machines, with commas between them."));
    form->addRow(tr("Only of sessions &on:"), m_machines);

    const auto update = [this] {
        m_onlyInUse->setEnabled(m_notify->isChecked());
        m_machines->setEnabled(m_notify->isChecked());
    };
    connect(m_notify, &QCheckBox::toggled, this, update);
    update();
}

void SettingsDialog::addPages()
{
    QFormLayout *form = addForm(
        u"pages"_s, tr("Session Pages"),
        tr("A loaded page can hold a few hundred MB of memory. One that is not loaded keeps its "
           "tab, and loads again when you go to it. Text that you typed there and did not send is "
           "lost."));
    QWidget *page = form->parentWidget();
    m_pagesLoaded = new QSpinBox(page);
    m_pagesLoaded->setObjectName(u"pagesLoaded"_s);
    m_pagesLoaded->setRange(1, 50);
    m_pagesLoaded->setValue(m_pages.loaded);
    m_pagesLoaded->setToolTip(tr("With more, the one that you have not looked at for longest is "
                                 "unloaded."));
    form->addRow(tr("Pages to keep &loaded:"), m_pagesLoaded);
    m_unloadPagesAfter = new QSpinBox(page);
    m_unloadPagesAfter->setObjectName(u"unloadPagesAfter"_s);
    m_unloadPagesAfter->setRange(0, 240);
    m_unloadPagesAfter->setSuffix(tr(" min"));
    m_unloadPagesAfter->setSpecialValueText(tr("Never"));
    m_unloadPagesAfter->setValue(
        int(std::chrono::duration_cast<std::chrono::minutes>(m_pages.unloadAfter).count()));
    m_unloadPagesAfter->setToolTip(tr("While the window is minimized or hidden."));
    form->addRow(tr("&Unload them all when hidden for:"), m_unloadPagesAfter);
}

void SettingsDialog::addAppLinks(CollectorData &collector)
{
    QFormLayout *form = addForm(
        u"appLinks"_s, tr("App Links"),
        tr("A session can be opened in its agent's app, such as Claude. When a program on this "
           "computer keeps several accounts of that app, High Raven can give it the link. Say for "
           "each account what to open, with {link} where the link goes. Without an address, or "
           "without that program, the app gets the link itself."));
    m_appLinks = new AppLinksPage(collector, m_linkTemplates, form->parentWidget());
    form->addRow(m_appLinks);
    m_middleClick = new QCheckBox(tr("A &middle click opens the custom link"), m_appLinks);
    m_middleClick->setObjectName(u"middleClickCustom"_s);
    m_middleClick->setChecked(m_isMiddleClickCustom);
    m_middleClick->setToolTip(tr("Otherwise it opens the default one. The key for the next session "
                                 "does the same. The menu of a session has both."));
    form->addRow(m_middleClick);
}

void SettingsDialog::addSessionLists(SessionLayouts &layouts)
{
    m_layouts = &layouts;
    const RowsLook &rows = layouts.set().rows();
    QFormLayout *form =
        addForm(u"sessionLists"_s, tr("Session Lists"),
                tr("How the rows of every session list look. Which parts a session has there is "
                   "in View > Session Layouts."));
    QWidget *page = form->parentWidget();
    const auto addBox = [&](const QString &name, const QString &title, const auto &values,
                            auto chosen) {
        auto *box = new QComboBox(page);
        box->setObjectName(name);
        for (const auto &[text, value] : values)
            box->addItem(text, int(value));
        box->setCurrentIndex(box->findData(int(chosen)));
        form->addRow(title, box);
        return box;
    };
    using Highlight = RowsLook::Highlight;
    using Spacing = RowsLook::Spacing;
    m_highlight =
        addBox(u"highlight"_s, tr("&Highlight the last active session:"),
               std::vector<std::pair<QString, Highlight>>{{tr("Off"), Highlight::Off},
                                                          {tr("For 15 seconds"), Highlight::Fades},
                                                          {tr("Always"), Highlight::Stays}},
               rows.highlight);
    m_highlight->setToolTip(tr("The last active session of each group. A list sorted by last "
                               "activity has no need for it, and never shows it."));
    m_spacing = addBox(u"spacing"_s, tr("S&pace between sessions:"),
                       std::vector<std::pair<QString, Spacing>>{{tr("Small"), Spacing::Tight},
                                                                {tr("Medium"), Spacing::Medium},
                                                                {tr("Large"), Spacing::Wide}},
                       rows.spacing);
    m_stripes = new QCheckBox(tr("&Shade every other session"), page);
    m_stripes->setObjectName(u"stripes"_s);
    m_stripes->setChecked(rows.stripes);
    form->addRow(m_stripes);
}

void SettingsDialog::addDock(const CollectorData &board)
{
    QFormLayout *form =
        addForm(u"dock"_s, tr("Dock Icon"),
                tr("The icon in the Dock can have two numbers. Each is how many sessions its own "
                   "filter lets in, and does not show when there are none."));
    addDockCount(form, board, &DockCounts::right, u"dockRight"_s,
                 tr("Number at the &right, in red"));
    addDockCount(form, board, &DockCounts::left, u"dockLeft"_s, tr("Number at the &left, in blue"));
}

void SettingsDialog::addDockCount(QFormLayout *form, const CollectorData &board,
                                  DockCount DockCounts::*which, const QString &name,
                                  const QString &text)
{
    QWidget *page = form->parentWidget();
    auto *isOn = new QCheckBox(text, page);
    isOn->setObjectName(name);
    isOn->setChecked((m_dock.*which).isOn);
    auto *choose = new QPushButton(tr("Choose Sessions..."), page);
    choose->setObjectName(name + u"Filter"_s);
    choose->setAutoDefault(false);
    choose->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    QLabel *chosen = dialogs::makeText(page, name + u"Chosen"_s);
    chosen->setForegroundRole(QPalette::PlaceholderText);
    const auto show = [this, which, choose, chosen, &board] {
        const DockCount &count = m_dock.*which;
        chosen->setText(count.filter.isEmpty()
                            ? tr("Counts all sessions")
                            : tr("Counts: %1").arg(texts::filter(count.filter, board.attention())));
        choose->setEnabled(count.isOn);
    };
    show();
    connect(isOn, &QCheckBox::toggled, this, [this, which, show](bool on) {
        (m_dock.*which).isOn = on;
        show();
    });
    connect(choose, &QPushButton::clicked, this, [this, which, show, &board] {
        FilterDialog dialog(board, (m_dock.*which).filter,
                            tr("The number on the Dock icon counts only these sessions."), this);
        dialog.setWindowTitle(tr("Sessions to count"));
        if (dialog.exec() != QDialog::Accepted)
            return;
        (m_dock.*which).filter = dialog.filter();
        show();
    });
    form->addRow(isOn, choose);
    form->addRow(chosen);
}

QString SettingsDialog::apply()
{
    if (m_pagesLoaded) {
        m_pages = {m_pagesLoaded->value(), std::chrono::minutes(m_unloadPagesAfter->value())};
    }
    if (m_appLinks) {
        if (const QString problem = m_appLinks->problem(); !problem.isEmpty()) {
            showPage(u"appLinks"_s);
            return problem;
        }
        m_linkTemplates = m_appLinks->templates();
        m_isMiddleClickCustom = m_middleClick->isChecked();
    }
    const QString problem = m_apply({.closeToTray = m_close->isChecked(),
                                     .minimizeToTray = m_minimize->isChecked(),
                                     .globalKey = m_key->keySequence(),
                                     .nextKey = m_nextKey->keySequence(),
                                     .dock = m_dock,
                                     .checkForUpdates = m_checkForUpdates->isChecked(),
                                     .confirmCloseTab = m_confirmCloseTab->isChecked(),
                                     .pages = m_pages,
                                     .linkTemplates = m_linkTemplates,
                                     .middleClickCustom = m_isMiddleClickCustom,
                                     .windowColor = QColor(m_windowColor->color())},
                                    m_startAtSignIn->isChecked());
    if (!problem.isEmpty()) {
        showPage(u"general"_s);
        return problem;
    }
    if (m_layouts) {
        SessionLayoutSet set = m_layouts->set();
        set.setRows({.highlight = RowsLook::Highlight(m_highlight->currentData().toInt()),
                     .spacing = RowsLook::Spacing(m_spacing->currentData().toInt()),
                     .stripes = m_stripes->isChecked()});
        // Those that cannot be written count until the program ends, and it says why.
        if (set != m_layouts->set())
            m_layouts->change(set);
    }
    if (!m_notices || !m_notices->canShow())
        return {};
    QString error;
    if (m_onlyInUse->isChecked() != m_notices->isOnlyInUse() &&
        !m_notices->setOnlyInUse(m_onlyInUse->isChecked(), &error))
        return error;
    // A name can hold a comma, so what nobody has touched stays as it was.
    if (m_machines->text() != joined(m_notices->machines()) &&
        !m_notices->setMachines(separated(m_machines->text()), &error))
        return error;
    if (m_notify->isChecked() != m_notices->isOn() &&
        !m_notices->setOn(m_notify->isChecked(), &error))
        return error;
    return {};
}

} // namespace highraven
