#include "ui/dashboard/DashboardActions.h"

#include "mirante/dashboard/DashboardDialog.h"
#include "mirante/dashboard/DashboardDisplay.h"
#include "mirante/dashboard/DashboardStore.h"
#include "mirante/dashboard/EditBar.h"
#include "mirante/dashboard/LayoutEditor.h"
#include "mirante/dashboard/PanelTypeList.h"
#include "mirante/dashboard/layout/LockState.h"
#include "mirante/dashboard/layout/Presets.h"
#include "mirante/look/PlainText.h"
#include "ui/CollectorButton.h"
#include "ui/NotificationsButton.h"
#include "ui/dashboard/DashboardFiles.h"
#include "ui/dashboard/DashboardFilterDialog.h"
#include "ui/data/CollectorData.h"
#include "ui/data/Texts.h"
#include "ui/style/Icons.h"

#include <QAction>
#include <QHBoxLayout>
#include <QMenu>
#include <QPushButton>
#include <QToolButton>

namespace highraven
{

namespace
{

// The text of the button's tooltip, with the key. The action's own texts are for the menu.
QToolButton *toolButton(QAction *action, const QString &name, QWidget *parent)
{
    auto *button = new QToolButton(parent);
    button->setObjectName(name);
    button->setDefaultAction(action);
    button->setAutoRaise(true);
    button->setIconSize(QSize(18, 18));
    button->setFocusPolicy(Qt::TabFocus);
    return button;
}

} // namespace

DashboardActions::DashboardActions(const mirante::DashboardServices &services, CollectorData *data,
                                   QWidget *window)
    : QObject(window),
      m_services(services),
      m_data(data),
      m_window(window),
      m_layouts(new QMenu(window))
{
    m_edit = add(tr("Edit Layout"), QKeySequence(Qt::Key_F2), &DashboardActions::toggleEditing);
    m_edit->setCheckable(true);
    m_edit->setIcon(icons::icon(icons::Icon::Edit));
    //: A button's name and its key
    m_edit->setToolTip(
        tr("%1 (%2)").arg(m_edit->text(), m_edit->shortcut().toString(QKeySequence::NativeText)));
    m_addPanel = add(tr("Add Panel"), {}, &DashboardActions::chooseNewPanel);
    m_addPanel->setIcon(icons::icon(icons::Icon::AddPanel));
    m_titleBars = add(tr("Show Hidden Title Bars"), {}, &DashboardActions::toggleHiddenTitleBars);
    m_titleBars->setObjectName(QStringLiteral("showHiddenTitleBars"));
    m_titleBars->setCheckable(true);
    m_titleBars->setIcon(icons::icon(icons::Icon::TitleBar));
    m_titleBars->setToolTip(
        tr("Show hidden title bars while editing. Without them, rest the mouse at the top edge of "
           "a panel to drag it."));
    m_titleBars->setVisible(data);
    m_undo = add(tr("Undo Layout Change"), QKeySequence::Undo, &DashboardActions::undo);
    m_undo->setIcon(icons::icon(icons::Icon::Undo));
    m_redo = add(tr("Redo Layout Change"), QKeySequence::Redo, &DashboardActions::redo);
    m_redo->setIcon(icons::icon(icons::Icon::Redo));
    m_maximize = add(tr("Maximize Panel"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_M),
                     &DashboardActions::toggleMaximized);
    services.display.setMaximizeKey(m_maximize->shortcut()); // for the button of each panel
    m_filter = add(tr("Dashboard Filter..."), {}, &DashboardActions::editFilter);
    m_filter->setObjectName(QStringLiteral("dashboardFilter"));
    m_filter->setVisible(data);
    m_details = add(tr("Edit Dashboard..."), {}, &DashboardActions::editDetails);
    m_duplicate = add(tr("Duplicate Dashboard"), {}, &DashboardActions::requestDuplicate);
    m_duplicate->setObjectName(QStringLiteral("duplicateDashboard"));
    m_export = add(tr("Export..."), {}, &DashboardActions::exportToFile);

    m_layouts->setTitle(tr("Starting Layout"));
    const QStringList names = mirante::presets::names();
    for (int i = 0; i < names.size(); ++i) {
        connect(m_layouts->addAction(names[i]), &QAction::triggered, this, [this, i] {
            const mirante::LayoutNode *tree =
                m_page ? m_services.store.layout(m_page->dashboard()) : nullptr;
            if (tree)
                m_services.store.setLayout(
                    m_page->dashboard(),
                    mirante::presets::build(i, *tree, [this](const mirante::Panel &panel) {
                        return m_services.editor.tabTitle(panel);
                    }));
        });
    }

    const auto changed = [this](const QString &dashboard) {
        if (m_page && m_page->dashboard() == dashboard)
            update();
    };
    connect(&services.store, &mirante::DashboardStore::layoutChanged, this, changed);
    connect(&services.store, &mirante::DashboardStore::filterChanged, this, changed);
    connect(&services.locks, &mirante::LockState::changed, this, changed);
    connect(&services.display, &mirante::DashboardDisplay::hidesTitleBarsChanged, this,
            &DashboardActions::update);
    connect(&services.display, &mirante::DashboardDisplay::showsHiddenTitleBarsChanged, this,
            &DashboardActions::update);
    if (data)
        connect(data, &CollectorData::attentionChanged, this, &DashboardActions::update);
    update();
}

QAction *DashboardActions::add(const QString &text, const QKeySequence &key,
                               void (DashboardActions::*command)())
{
    auto *action = new QAction(text, this);
    action->setShortcut(key);
    action->setIconVisibleInMenu(false);
    connect(action, &QAction::triggered, this, command);
    // In the window too, so the key works while the menu bar is hidden or the system's.
    m_window->addAction(action);
    return action;
}

void DashboardActions::setPage(mirante::DashboardPage *page)
{
    if (m_page)
        disconnect(m_page, nullptr, this, nullptr);
    m_page = page;
    if (page)
        connect(page, &mirante::DashboardPage::maximizedChanged, this, &DashboardActions::update);
    update();
}

void DashboardActions::fillEditMenu(QMenu *menu) const
{
    menu->addAction(m_undo);
    menu->addAction(m_redo);
}

void DashboardActions::fillDashboardMenu(QMenu *menu) const
{
    menu->addAction(m_edit);
    menu->addAction(m_addPanel);
    menu->addMenu(m_layouts);
    menu->addAction(m_titleBars);
    menu->addSeparator();
    menu->addAction(m_maximize);
    menu->addAction(m_filter);
}

QWidget *DashboardActions::makeButtons(QWidget *parent)
{
    auto *row = new QWidget(parent);
    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(2);

    if (m_data) {
        layout->addWidget(new CollectorButton(*m_data, row));
        if (NotificationsButton::isPossible(m_services.registry))
            layout->addWidget(new NotificationsButton(m_services.registry, row));
    }
    if (m_data)
        layout->addWidget(toolButton(m_filter, QStringLiteral("dashboardFilterButton"), row));
    layout->addWidget(toolButton(m_edit, QStringLiteral("editButton"), row));
    return row;
}

QWidget *DashboardActions::makeEditBar(QWidget *parent)
{
    m_editBar = new mirante::EditBar(parent);
    QHBoxLayout *row = m_editBar->row();
    m_addButton = toolButton(m_addPanel, QStringLiteral("addPanelButton"), m_editBar);
    m_addButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    row->addWidget(m_addButton);
    auto *layouts = new QToolButton(m_editBar);
    layouts->setObjectName(QStringLiteral("layoutsButton"));
    layouts->setText(tr("Layout"));
    layouts->setToolTip(tr("Starting layouts. The panels stay."));
    layouts->setAutoRaise(true);
    layouts->setFocusPolicy(Qt::TabFocus);
    layouts->setPopupMode(QToolButton::InstantPopup);
    layouts->setMenu(m_layouts);
    row->addWidget(layouts);
    if (m_data)
        row->addWidget(toolButton(m_titleBars, QStringLiteral("hiddenTitleBarsButton"), m_editBar));
    row->addWidget(toolButton(m_undo, QStringLiteral("undoButton"), m_editBar));
    row->addWidget(toolButton(m_redo, QStringLiteral("redoButton"), m_editBar));
    row->addSpacing(6);
    auto *done = new QPushButton(tr("Done"), m_editBar);
    done->setObjectName(QStringLiteral("doneEditingButton"));
    done->setAutoDefault(false);
    connect(done, &QPushButton::clicked, m_edit, &QAction::trigger);
    row->addWidget(done);
    update();
    return m_editBar;
}

void DashboardActions::update()
{
    const QString dashboard = m_page ? m_page->dashboard() : QString();
    const bool unlocked = m_page && m_services.locks.isUnlocked(dashboard);
    m_edit->setEnabled(m_page);
    m_edit->setChecked(unlocked);
    m_addPanel->setEnabled(unlocked);
    m_layouts->setEnabled(unlocked);
    m_layouts->menuAction()->setEnabled(unlocked);
    m_titleBars->setEnabled(unlocked && hasHiddenTitleBars());
    m_titleBars->setChecked(m_services.display.showsHiddenTitleBars());
    m_undo->setEnabled(unlocked && m_services.store.canUndo(dashboard));
    m_redo->setEnabled(unlocked && m_services.store.canRedo(dashboard));
    m_maximize->setEnabled(m_page);
    m_maximize->setText(m_page && m_page->isCellMaximized() ? tr("Restore Panel")
                                                            : tr("Maximize Panel"));
    const mirante::Dashboard *shown = m_page ? m_services.store.find(dashboard) : nullptr;
    const SessionFilter filter = SessionFilter::fromJson(shown ? shown->filter : QJsonObject());
    m_filter->setEnabled(m_page);
    m_filter->setIcon(icons::icon(filter.isEmpty() ? icons::Icon::Filter : icons::Icon::FilterOn));
    m_filter->setToolTip(
        filter.isEmpty()
            ? tr("Dashboard Filter")
            : mirante::plainToolTip(
                  tr("Dashboard Filter: %1")
                      .arg(texts::filter(filter, m_data ? m_data->attention() : AttentionChoices(),
                                         texts::ProjectNames::Full))));
    m_details->setEnabled(m_page);
    m_duplicate->setEnabled(m_page);
    m_export->setEnabled(m_page);
    if (m_editBar)
        m_editBar->setVisible(unlocked);
}

bool DashboardActions::hasHiddenTitleBars() const
{
    const mirante::LayoutNode *tree =
        m_page ? m_services.store.layout(m_page->dashboard()) : nullptr;
    if (!tree)
        return false;
    const bool hidesAll = m_services.display.hidesTitleBars();
    bool isFound = false;
    mirante::layout::forEachPanel(*tree, [&](const mirante::Panel &panel) {
        isFound = isFound || hidesAll || panel.hidesHeader;
    });
    return isFound;
}

void DashboardActions::toggleEditing()
{
    if (m_page)
        m_services.locks.setUnlocked(m_page->dashboard(),
                                     !m_services.locks.isUnlocked(m_page->dashboard()));
    update(); // the click has checked the action by itself
}

void DashboardActions::chooseNewPanel()
{
    if (!m_page || !m_addButton)
        return;
    auto *popup = new mirante::PanelTypePopup(m_services.registry, m_window);
    connect(popup, &mirante::PanelTypePopup::picked, this, [this](const QString &type) {
        if (m_page)
            m_page->addPanel(type);
    });
    connect(popup, &mirante::PanelTypePopup::dragStarted, this, [this](const QString &type) {
        if (m_page)
            m_services.editor.dragNewPanel(m_page, type);
    });
    popup->showUnder(m_addButton);
}

void DashboardActions::undo()
{
    if (m_page)
        m_services.store.undo(m_page->dashboard());
}

void DashboardActions::redo()
{
    if (m_page)
        m_services.store.redo(m_page->dashboard());
}

void DashboardActions::toggleMaximized()
{
    if (m_page)
        m_page->toggleMaximized();
}

void DashboardActions::toggleHiddenTitleBars()
{
    m_services.display.setShowsHiddenTitleBars(!m_services.display.showsHiddenTitleBars());
}

void DashboardActions::editDetails()
{
    if (m_page)
        mirante::DashboardDialog::edit(m_services.store, m_page->dashboard(), m_window);
}

void DashboardActions::requestDuplicate()
{
    if (m_page)
        emit duplicateRequested(m_page->dashboard());
}

void DashboardActions::editFilter()
{
    if (m_page && m_data)
        DashboardFilterDialog::edit(m_services.store, m_page->dashboard(), *m_data, m_window);
}

void DashboardActions::exportToFile()
{
    if (m_page)
        dashboardfiles::exportTo(m_services.store, m_data ? &m_data->layouts() : nullptr,
                                 m_page->dashboard(), m_window);
}

} // namespace highraven
