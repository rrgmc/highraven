#include "ui/SettingsDialog.h"

#include "dialogs/ColorChooser.h"
#include "dialogs/DialogParts.h"
#include "dialogs/FrameColor.h"
#include "dialogs/PlainText.h"
#include "dialogs/SettingsPage.h"
#include "notices/Notices.h"
#include "platform/gui/Desktop.h"
#include "ui/AppLinksPage.h"
#include "ui/data/CollectorData.h"
#include "ui/data/SessionLayouts.h"
#include "ui/data/Texts.h"
#include "ui/sessions/FilterDialog.h"
#include "ui/sessions/PillsDialog.h"
#include "ui/sessions/SessionLayoutsDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>

#include <algorithm>
#include <chrono>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// What keeps the app in the menu bar or the notification area, one bit for each.
enum KeepInTray { kNever = 0, kOnClose = 1, kOnMinimize = 2 };

// By name, each once whatever its case, as Notices compares them.
QStringList knownMachines(const CollectorData *data, const QStringList &chosen)
{
    QStringList names = chosen;
    const auto add = [&names](const QString &name) {
        if (!name.isEmpty() && !names.contains(name, Qt::CaseInsensitive))
            names.append(name);
    };
    if (data) {
        for (const SessionPointer &known : data->sessions())
            add(known->session.machine);
        for (const MachineLoad &load : data->machineLoads())
            add(load.machine);
    }
    std::ranges::sort(names, [](const QString &a, const QString &b) {
        return QString::localeAwareCompare(a, b) < 0;
    });
    return names;
}

QPushButton *makeButton(const QString &name, const QString &text, QWidget *parent)
{
    auto *button = new QPushButton(text, parent);
    button->setObjectName(name);
    button->setAutoDefault(false);
    button->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    return button;
}

} // namespace

SettingsDialog::SettingsDialog(const UiSettings &settings, const Parts &parts, Apply apply,
                               QWidget *parent)
    : PagedDialog(parent),
      m_notices(parts.notices),
      m_data(parts.data),
      m_apply(std::move(apply)),
      m_dock(settings.dock),
      m_pages(settings.pages),
      m_isWorkAnimated(settings.animatesWork),
      m_linkTemplates(settings.linkTemplates),
      m_isMiddleClickCustom(settings.middleClickCustom)
{
    setObjectName(u"settingsDialog"_s);
    setWindowTitle(tr("Settings"));
    addGeneral(settings, parts);
    addAppearance(settings, parts);
    if (m_notices)
        addNotifications(parts);
    if (m_data)
        addOpening();
}

void SettingsDialog::addGeneral(const UiSettings &settings, const Parts &parts)
{
    const bool isMac = desktop::macLook();
    SettingsPage *page = addPage(u"general"_s, tr("General"));
    SettingsCard *card = page->addCard();
    m_startAtSignIn = card->addSwitch(u"startAtSignIn"_s, tr("Start High Raven when I sign in"),
                                      parts.startAtSignIn.value_or(false));
    m_startAtSignIn->setEnabled(parts.startAtSignIn.has_value());

    m_keepInTray = card->addChoice(u"keepInTray"_s, isMac ? tr("Keep it in the menu bar")
                                                          : tr("Keep it in the notification area"));
    m_keepInTray->addItem(tr("Never"), kNever);
    m_keepInTray->addItem(tr("When its window closes"), kOnClose);
    m_keepInTray->addItem(tr("When it closes or is minimized"), kOnClose | kOnMinimize);
    const int kept =
        (settings.closeToTray ? kOnClose : 0) | (settings.minimizeToTray ? kOnMinimize : 0);
    // Not offered, but config.json can have it.
    if (kept == kOnMinimize)
        m_keepInTray->addItem(tr("When it is minimized"), kOnMinimize);
    m_keepInTray->setCurrentIndex(m_keepInTray->findData(kept));
    m_keepInTray->setEnabled(parts.hasTray);
    m_keepInTray->setToolTip(tr("Notifications show only while High Raven runs. Kept there, it "
                                "also starts hidden when you sign in."));
    if (!parts.hasTray)
        card->addText(u"noTray"_s, tr("This desktop has no place for the icon."));

    m_confirmCloseTab = card->addSwitch(
        u"confirmCloseTab"_s, tr("Ask before a dashboard's tab closes"), settings.confirmCloseTab);
    m_checkForUpdates = card->addSwitch(u"checkForUpdates"_s, tr("Check for updates once a day"),
                                        settings.checkForUpdates);
    m_checkForUpdates->setToolTip(tr("Asks GitHub for the latest version, and tells you when it is "
                                     "newer. It sends only the version that you have."));

    SettingsCard *keys = page->addCard(tr("Keys in every program"),
                                       isMac ? tr("They need Command, Option or Control.")
                                             : tr("They need Ctrl, Alt or Win."));
    const auto addKey = [keys](const QString &name, const QString &text, const QKeySequence &key) {
        auto *field = new QKeySequenceEdit(key, keys);
        field->setObjectName(name);
        field->setMaximumSequenceLength(1);
        field->setClearButtonEnabled(true);
        field->setFixedWidth(190);
        keys->addRow(text, field);
        return field;
    };
    m_key = addKey(u"globalKey"_s, tr("Show or hide High Raven"), settings.globalKey);
    m_nextKey = addKey(u"nextKey"_s, tr("Go to the next session that needs you"), settings.nextKey);
    m_nextKey->setToolTip(tr("The one that has waited longest comes first, and each press goes to "
                             "the next. It opens where a middle click on it does, or else in its "
                             "details window."));
}

void SettingsDialog::addAppearance(const UiSettings &settings, const Parts &parts)
{
    SettingsPage *page = addPage(u"appearance"_s, tr("Appearance"));
    SettingsCard *window = page->addCard();
    m_windowColor = new ColorChooser(framecolor::presets(), tr("Window color"), window);
    m_windowColor->setObjectName(u"windowColor"_s);
    m_windowColor->setColor(settings.windowColor.isValid() ? settings.windowColor.name()
                                                           : QString());
    m_windowColor->setToolTip(tr("Of the title bar, the toolbar, the row of the dashboards' tabs "
                                 "and the gaps between the panels, in every window of High Raven "
                                 "on this computer."));
    window->addRow(tr("Window color"), m_windowColor);
    if (!m_data)
        return;
    addSessionLists(*page);
    if (!parts.hasDock)
        return;
    SettingsCard *dock =
        page->addCard(tr("Dock icon"), tr("Each number is how many sessions its own filter lets "
                                          "in, and does not show when there are none."));
    addDockCount(*dock, &DockCounts::right, u"dockRight"_s, tr("Number at the right, in red"));
    addDockCount(*dock, &DockCounts::left, u"dockLeft"_s, tr("Number at the left, in blue"));
}

void SettingsDialog::addSessionLists(SettingsPage &page)
{
    const RowsLook &rows = m_data->layouts().set().rows();
    SettingsCard *card = page.addCard(tr("Session lists"));
    const auto addBox = [card](const QString &name, const QString &title, const auto &values,
                               auto chosen) {
        QComboBox *box = card->addChoice(name, title);
        for (const auto &[text, value] : values)
            box->addItem(text, int(value));
        box->setCurrentIndex(box->findData(int(chosen)));
        return box;
    };
    using Highlight = RowsLook::Highlight;
    using Spacing = RowsLook::Spacing;
    m_highlight =
        addBox(u"highlight"_s, tr("Highlight the last active session"),
               std::vector<std::pair<QString, Highlight>>{{tr("Off"), Highlight::Off},
                                                          {tr("For 15 seconds"), Highlight::Fades},
                                                          {tr("Always"), Highlight::Stays}},
               rows.highlight);
    m_highlight->setToolTip(tr("The last active session of each group. A list sorted by last "
                               "activity has no need for it, and never shows it."));
    m_spacing = addBox(u"spacing"_s, tr("Space between sessions"),
                       std::vector<std::pair<QString, Spacing>>{{tr("Small"), Spacing::Tight},
                                                                {tr("Medium"), Spacing::Medium},
                                                                {tr("Large"), Spacing::Wide}},
                       rows.spacing);
    m_equalHeights = card->addSwitch(u"equalHeights"_s, tr("Same height for all sessions"),
                                     rows.equalHeights);
    m_equalHeights->setToolTip(tr("Every session in a list is as high as the highest one. The "
                                  "lines of branches do not count for that, so a session with "
                                  "many of them can be higher."));
    m_stripes = card->addSwitch(u"stripes"_s, tr("Shade every other session"), rows.stripes);
    m_edges = card->addSwitch(u"edges"_s, tr("Colored bar on sessions that need you"), rows.edges);
    m_edges->setToolTip(tr("The bar at the left of a session that needs input, stopped with an "
                           "error or has a blocked pull request. Without it the badges still say "
                           "so. The colors of groups stay."));
    m_animatesWork =
        card->addSwitch(u"animatesWork"_s, tr("Animate sessions at work"), m_isWorkAnimated);
    m_animatesWork->setToolTip(tr("The dot of a session at work fades slowly, and a light glides "
                                  "along its progress. Without it High Raven uses a little less "
                                  "power. It is also off when the system asks for less motion."));

    // Both have a window of their own, whose changes count at once.
    auto *more = new QWidget(card);
    auto *layouts = makeButton(u"sessionLayouts"_s, tr("Session Layouts..."), more);
    auto *pills = makeButton(u"customizePills"_s, tr("Customize Pills..."), more);
    pills->setEnabled(m_data->hasLooks()); // the collector has them
    connect(m_data, &CollectorData::reloaded, pills,
            [this, pills] { pills->setEnabled(m_data->hasLooks()); });
    connect(layouts, &QPushButton::clicked, this, [this] {
        SessionLayouts &all = m_data->layouts();
        SessionLayoutsDialog::edit(all, m_data->looks(), all.set().standard().id, this);
    });
    connect(pills, &QPushButton::clicked, this, [this] { PillsDialog(*m_data, {}, this).exec(); });
    auto *row = new QHBoxLayout(more);
    row->setContentsMargins(0, 0, 0, 0);
    row->addWidget(new QLabel(tr("What a session shows"), more));
    row->addStretch(1);
    row->addWidget(layouts);
    row->addWidget(pills);
    card->addRow(more);
}

void SettingsDialog::addDockCount(SettingsCard &card, DockCount DockCounts::*which,
                                  const QString &name, const QString &text)
{
    QCheckBox *isOn = card.addSwitch(name, text, (m_dock.*which).isOn);
    auto *filter = new QWidget(&card);
    QLabel *chosen = dialogs::makeText(filter, name + u"Chosen"_s);
    chosen->setForegroundRole(QPalette::PlaceholderText);
    QPushButton *choose = makeButton(name + u"Filter"_s, tr("Choose Sessions..."), filter);
    auto *row = new QHBoxLayout(filter);
    row->setContentsMargins(0, 0, 0, 0);
    row->addWidget(chosen, 1);
    row->addWidget(choose);
    card.addRow(filter);
    const auto show = [this, which, filter, chosen, &card] {
        const DockCount &count = m_dock.*which;
        chosen->setText(
            count.filter.isEmpty()
                ? tr("Counts all sessions")
                : tr("Counts: %1").arg(texts::filter(count.filter, m_data->attention())));
        chosen->setToolTip(dialogs::plainToolTip(
            texts::filter(count.filter, m_data->attention(), texts::ProjectNames::Full)));
        card.setRowVisible(filter, count.isOn);
    };
    show();
    connect(isOn, &QCheckBox::toggled, this, [this, which, show](bool on) {
        (m_dock.*which).isOn = on;
        show();
    });
    connect(choose, &QPushButton::clicked, this, [this, which, show] {
        FilterDialog dialog(*m_data, (m_dock.*which).filter,
                            tr("The number on the Dock icon counts only these sessions."), this);
        dialog.setWindowTitle(tr("Sessions to count"));
        if (dialog.exec() != QDialog::Accepted)
            return;
        (m_dock.*which).filter = dialog.filter();
        show();
    });
}

void SettingsDialog::addNotifications(const Parts &parts)
{
    SettingsPage *page =
        addPage(u"notifications"_s, tr("Notifications"),
                tr("High Raven shows them while it runs, also when its window is hidden."));
    SettingsCard *card = page->addCard(tr("This computer"));
    const bool canShow = m_notices->canShow();
    m_notify = card->addSwitch(u"notify"_s, tr("Show notifications"), canShow && m_notices->isOn());
    m_notify->setEnabled(canShow);
    if (!canShow) {
        const QString why = m_notices->whyNone();
        card->addText(u"whyNone"_s, why.isEmpty() ? tr("This copy shows none.")
                                                  : tr("This copy shows none: %1.").arg(why));
    } else if (m_notices->system() == Notifier::Setting::Off) {
        card->addText(u"offInSystem"_s, tr("They are turned off in the system's settings."));
    } else if (const QString error = m_notices->lastError(); !error.isEmpty()) {
        card->addText(u"lastError"_s, tr("The last one did not show: %1").arg(error));
    }
    m_onlyInUse = card->addSwitch(u"onlyInUse"_s, tr("Only when I use this computer"),
                                  m_notices->isOnlyInUse());
    m_onlyInUse->setToolTip(tr("While you use another computer, that one shows them."));
    addSounds(*page);

    if (parts.openNoticeRules) {
        SettingsCard *all = page->addCard(tr("All computers"));
        QPushButton *open = makeButton(u"noticeRules"_s, tr("Collector Settings..."), all);
        connect(open, &QPushButton::clicked, this, [this, open = parts.openNoticeRules] {
            say(open() ? QString()
                       : tr("The collector's app does not run on this computer. Start it, and try "
                            "again."));
        });
        all->addRow(tr("What you are told of"), open);
    }
    addMachines(*page);

    const auto update = [this] {
        m_onlyInUse->setEnabled(m_notify->isChecked());
        m_soundCard->setEnabled(m_notify->isChecked());
        m_whichMachines->setEnabled(m_notify->isChecked());
        for (QCheckBox *machine : std::as_const(m_machines))
            machine->setEnabled(m_notify->isChecked());
    };
    connect(m_notify, &QCheckBox::toggled, this, update);
    update();
}

void SettingsDialog::addSounds(SettingsPage &page)
{
    SettingsCard *card = page.addCard(tr("Sounds"));
    m_soundCard = card;
    const auto add = [this, card](const QString &name, const QString &text, const QString &chosen) {
        auto *field = new QWidget(card);
        auto *row = new QHBoxLayout(field);
        row->setContentsMargins({});
        auto *sounds = new QComboBox(field);
        sounds->setObjectName(name);
        sounds->addItem(tr("None"), QString());
        sounds->addItem(tr("Default"), kDefaultSound);
        for (const SystemSound &sound : systemSounds())
            sounds->addItem(sound.text, sound.name);
        sounds->setCurrentIndex(sounds->findData(knownSound(chosen)));
        QPushButton *hear = makeButton(name + u"Try"_s, tr("Try"), field);
        hear->setToolTip(tr("Shows an example of a notification, with this sound. You hear nothing "
                            "when the system's settings turn the sound off."));
        connect(hear, &QPushButton::clicked, this,
                [this, sounds] { m_notices->showExample(sounds->currentData().toString()); });
        row->addWidget(sounds);
        row->addWidget(hear);
        card->addRow(text, field);
        return sounds;
    };
    const NoticeSounds &chosen = m_notices->sounds();
    m_sounds.questions = add(u"soundOfQuestions"_s, tr("Questions"), chosen.questions);
    m_sounds.failures =
        add(u"soundOfFailures"_s, tr("Failed turns and stuck sessions"), chosen.failures);
    m_sounds.others = add(u"soundOfOthers"_s, tr("Everything else"), chosen.others);
}

void SettingsDialog::addMachines(SettingsPage &page)
{
    const QStringList chosen = m_notices->machines();
    SettingsCard *card = page.addMore(tr("Machines"));
    m_whichMachines = card->addChoice(u"whichMachines"_s, tr("Only of sessions on"));
    m_whichMachines->addItems({tr("Every machine"), tr("The machines I choose")});
    m_whichMachines->setCurrentIndex(chosen.isEmpty() ? 0 : 1);
    for (const QString &name : knownMachines(m_data, chosen))
        m_machines.append(card->addSwitch(u"machine"_s, name, chosen.contains(name)));
    QLabel *none = card->addText(u"noMachine"_s, tr("None is known yet. A machine shows here with "
                                                    "its first session."));
    const auto show = [this, card, none] {
        const bool canChoose = m_whichMachines->currentIndex() == 1;
        for (QCheckBox *machine : std::as_const(m_machines))
            card->setRowVisible(machine, canChoose);
        card->setRowVisible(none, canChoose && m_machines.isEmpty());
    };
    connect(m_whichMachines, &QComboBox::currentIndexChanged, this, show);
    show();
    page.addChange([this] { return m_whichMachines->currentIndex() == 1; });
    page.countChanges();
}

QStringList SettingsDialog::machines() const
{
    QStringList names;
    if (m_whichMachines->currentIndex() == 1) {
        for (const QCheckBox *machine : m_machines) {
            if (machine->isChecked())
                names.append(machine->text());
        }
    }
    return names;
}

void SettingsDialog::addOpening()
{
    SettingsPage *page = addPage(u"opening"_s, tr("Opening Sessions"));
    SettingsCard *links = page->addCard(
        tr("In the agent's app"),
        tr("When a program on this computer keeps several accounts of an app such as Claude, High "
           "Raven can give it the link. Say for each account what to open, with {link} where the "
           "link goes. Without an address, the app gets the link itself."));
    m_appLinks = new AppLinksPage(*m_data, m_linkTemplates, links);
    links->addRow(m_appLinks);
    m_middleClick = links->addSwitch(
        u"middleClickCustom"_s, tr("A middle click opens the custom link"), m_isMiddleClickCustom);
    m_middleClick->setToolTip(tr("Otherwise it opens the default one. The key for the next session "
                                 "does the same. The menu of a session has both."));
    if (!m_data->showsPages())
        return;

    SettingsCard *pages = page->addMore(
        tr("Pages in tabs"),
        tr("A loaded page can hold a few hundred MB of memory. One that is not loaded keeps its "
           "tab, and loads again when you go to it. Text that you typed there and did not send is "
           "lost."));
    m_pagesLoaded = new QSpinBox(pages);
    m_pagesLoaded->setObjectName(u"pagesLoaded"_s);
    m_pagesLoaded->setRange(1, 50);
    m_pagesLoaded->setValue(m_pages.loaded);
    m_pagesLoaded->setToolTip(tr("With more, the one that you have not looked at for longest is "
                                 "unloaded."));
    pages->addRow(tr("Pages to keep loaded"), m_pagesLoaded);
    m_unloadPagesAfter = new QSpinBox(pages);
    m_unloadPagesAfter->setObjectName(u"unloadPagesAfter"_s);
    m_unloadPagesAfter->setRange(0, 240);
    m_unloadPagesAfter->setSuffix(tr(" min"));
    m_unloadPagesAfter->setSpecialValueText(tr("Never"));
    m_unloadPagesAfter->setValue(
        int(std::chrono::duration_cast<std::chrono::minutes>(m_pages.unloadAfter).count()));
    m_unloadPagesAfter->setToolTip(tr("While another tab is shown, or the window is minimized or "
                                      "hidden."));
    pages->addRow(tr("Unload them when not looked at for"), m_unloadPagesAfter);
    page->addChange([this] { return m_pagesLoaded->value() != PageLimits().loaded; });
    page->addChange([this] {
        return std::chrono::minutes(m_unloadPagesAfter->value()) != PageLimits().unloadAfter;
    });
    page->countChanges();
}

QString SettingsDialog::apply()
{
    if (m_pagesLoaded) {
        m_pages = {m_pagesLoaded->value(), std::chrono::minutes(m_unloadPagesAfter->value())};
    }
    if (m_appLinks) {
        if (const QString problem = m_appLinks->problem(); !problem.isEmpty()) {
            showField(m_appLinks);
            return problem;
        }
        m_linkTemplates = m_appLinks->templates();
        m_isMiddleClickCustom = m_middleClick->isChecked();
    }
    if (m_whichMachines && m_whichMachines->isEnabled() && m_whichMachines->currentIndex() == 1 &&
        machines().isEmpty()) {
        showField(m_whichMachines);
        return tr("Choose at least one machine, or every machine.");
    }
    if (m_animatesWork)
        m_isWorkAnimated = m_animatesWork->isChecked();
    const int kept = m_keepInTray->currentData().toInt();
    const QString problem = m_apply({.closeToTray = (kept & kOnClose) != 0,
                                     .minimizeToTray = (kept & kOnMinimize) != 0,
                                     .globalKey = m_key->keySequence(),
                                     .nextKey = m_nextKey->keySequence(),
                                     .dock = m_dock,
                                     .checkForUpdates = m_checkForUpdates->isChecked(),
                                     .confirmCloseTab = m_confirmCloseTab->isChecked(),
                                     .pages = m_pages,
                                     .linkTemplates = m_linkTemplates,
                                     .middleClickCustom = m_isMiddleClickCustom,
                                     .animatesWork = m_isWorkAnimated,
                                     .windowColor = QColor(m_windowColor->color())},
                                    m_startAtSignIn->isChecked());
    if (!problem.isEmpty()) {
        showPage(u"general"_s);
        return problem;
    }
    if (m_highlight) {
        SessionLayouts &layouts = m_data->layouts();
        SessionLayoutSet set = layouts.set();
        set.setRows({.highlight = RowsLook::Highlight(m_highlight->currentData().toInt()),
                     .spacing = RowsLook::Spacing(m_spacing->currentData().toInt()),
                     .stripes = m_stripes->isChecked(),
                     .edges = m_edges->isChecked(),
                     .equalHeights = m_equalHeights->isChecked()});
        // Those that cannot be written count until the program ends, and it says why.
        if (set != layouts.set())
            layouts.change(set);
    }
    if (!m_notices || !m_notices->canShow())
        return {};
    QString error;
    if (m_onlyInUse->isChecked() != m_notices->isOnlyInUse() &&
        !m_notices->setOnlyInUse(m_onlyInUse->isChecked(), &error))
        return error;
    const NoticeSounds sounds{.questions = m_sounds.questions->currentData().toString(),
                              .failures = m_sounds.failures->currentData().toString(),
                              .others = m_sounds.others->currentData().toString()};
    if (sounds != m_notices->sounds() && !m_notices->setSounds(sounds, &error))
        return error;
    // Turned off, the choice of machines cannot be changed, and one without any is not taken.
    if (m_notify->isChecked() && machines() != m_notices->machines() &&
        !m_notices->setMachines(machines(), &error))
        return error;
    if (m_notify->isChecked() != m_notices->isOn() &&
        !m_notices->setOn(m_notify->isChecked(), &error))
        return error;
    return {};
}

} // namespace highraven
