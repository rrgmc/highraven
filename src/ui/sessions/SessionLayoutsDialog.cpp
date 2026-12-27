#include "ui/sessions/SessionLayoutsDialog.h"

#include "dialogs/DialogParts.h"
#include "ui/data/SessionLayouts.h"
#include "ui/sessions/LayoutPreview.h"
#include "ui/sessions/SessionLayoutDialog.h"
#include "ui/style/Icons.h"

#include <QAction>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QScreen>
#include <QSignalBlocker>
#include <QToolBar>
#include <QVBoxLayout>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kListWidth = 220;
constexpr QSize kSize{1100, 560}; // where the screen has the room

// How many panels use it, with those that follow the default.
int panelsWith(const SessionLayouts &layouts, const QString &id)
{
    const QStringList lists = layouts.chosenByLists();
    return int(std::ranges::count_if(
        lists, [&](const QString &chosen) { return layouts.set().used(chosen).id == id; }));
}

} // namespace

SessionLayoutsDialog::SessionLayoutsDialog(SessionLayouts &layouts, const QString &selected,
                                           const PillLooks &looks, QWidget *parent)
    : QDialog(parent), m_layouts(layouts), m_looks(looks)
{
    setObjectName(u"sessionLayoutsDialog"_s);
    setWindowTitle(tr("Session Layouts"));
    m_list = new QListWidget(this);
    m_list->setObjectName(u"layoutList"_s);
    m_list->setAccessibleName(tr("Session layouts"));
    m_use = dialogs::makeText(this, u"layoutUse"_s);
    m_use->setForegroundRole(QPalette::PlaceholderText);
    m_use->setToolTip(tr("On all dashboards of this computer, open or not. Panels that follow the "
                         "default count for the default."));
    auto *side = new QWidget(this);
    side->setFixedWidth(kListWidth);
    auto *column = new QVBoxLayout(side);
    column->setContentsMargins(0, 0, 0, 0);
    column->addWidget(m_list, 1);
    column->addWidget(m_use);
    m_preview = new LayoutPreview(looks, layouts.set().rows(), this);

    auto *both = new QHBoxLayout;
    both->setSpacing(12);
    both->addWidget(side);
    both->addWidget(m_preview, 1);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *all = new QVBoxLayout(this);
    all->addWidget(makeCommands());
    all->addLayout(both, 1);
    all->addWidget(buttons);

    connect(m_list, &QListWidget::currentItemChanged, this, &SessionLayoutsDialog::showSelected);
    connect(m_list, &QListWidget::itemActivated, this, &SessionLayoutsDialog::editSelected);
    showList(selected);
    m_list->setFocus();
    const QSize room = screen()->availableGeometry().size();
    resize(kSize.boundedTo({room.width() * 95 / 100, room.height() * 9 / 10}));
}

QToolBar *SessionLayoutsDialog::makeCommands()
{
    auto *bar = new QToolBar(tr("Commands"), this);
    bar->setObjectName(u"layoutCommands"_s);
    bar->setIconSize({16, 16});
    bar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    const auto command = [this, bar](icons::Icon icon, const QString &text, const QString &name,
                                     const QString &toolTip, auto does) {
        QAction *action = bar->addAction(icons::icon(icon), text);
        action->setObjectName(name);
        action->setToolTip(toolTip);
        connect(action, &QAction::triggered, this, does);
        return action;
    };
    command(icons::Icon::Plus, tr("Add..."), u"addLayout"_s, tr("Make a new layout"),
            &SessionLayoutsDialog::add);
    m_edit = command(icons::Icon::Edit, tr("Edit..."), u"editLayout"_s, {},
                     &SessionLayoutsDialog::editSelected);
    command(icons::Icon::Duplicate, tr("Duplicate..."), u"duplicateLayout"_s,
            tr("Make a new layout that starts as this one"), &SessionLayoutsDialog::duplicate);
    m_delete = command(icons::Icon::Delete, tr("Delete..."), u"deleteLayout"_s, {},
                       &SessionLayoutsDialog::remove);
    m_reset = command(icons::Icon::Undo, tr("Reset..."), u"resetLayout"_s, {},
                      &SessionLayoutsDialog::reset);
    bar->addSeparator();
    m_makeDefault =
        command(icons::Icon::Default, tr("Make Default"), u"makeDefaultLayout"_s,
                tr("New session lists follow the default layout, and so do those that have chosen "
                   "no other."),
                &SessionLayoutsDialog::makeDefault);
    return bar;
}

void SessionLayoutsDialog::setConfirm(std::function<bool(const QString &name)> confirm)
{
    m_confirm = std::move(confirm);
}

void SessionLayoutsDialog::add()
{
    SessionLayoutDialog dialog({.name = tr("New layout")}, m_looks, m_layouts.set().rows(), 0,
                               this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    SessionLayoutSet set = m_layouts.set();
    const QString made = set.add(dialog.layoutName(), dialog.look());
    m_layouts.change(set);
    showList(made);
}

void SessionLayoutsDialog::editSelected()
{
    const QString id = selected();
    editOne(m_layouts, m_looks, id, this);
    showList(id);
}

void SessionLayoutsDialog::duplicate()
{
    // The copy keeps what a newer version put in the original, so it is made first.
    SessionLayoutSet set = m_layouts.set();
    const QString made = set.duplicate(selected());
    const SessionLayout *copy = set.find(made);
    if (!copy)
        return;
    SessionLayoutDialog dialog(*copy, m_looks, m_layouts.set().rows(), 0, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    set.rename(made, dialog.layoutName());
    set.setLook(made, dialog.look());
    m_layouts.change(set);
    showList(made);
}

bool SessionLayoutsDialog::confirm(const QString &title, const QString &question,
                                   const QString &effect, const QString &yes, const QString &name)
{
    if (m_confirm)
        return m_confirm(name);
    QMessageBox box(QMessageBox::Warning, title, question, QMessageBox::Cancel, this);
    box.setInformativeText(effect);
    box.setTextFormat(Qt::PlainText);
    box.setObjectName(u"confirmLayout"_s);
    const QPushButton *button = box.addButton(yes, QMessageBox::DestructiveRole);
    box.setDefaultButton(QMessageBox::Cancel);
    box.exec();
    return box.clickedButton() == static_cast<const QAbstractButton *>(button);
}

void SessionLayoutsDialog::remove()
{
    const SessionLayout *layout = current();
    if (!layout || layout->isBuiltIn)
        return;
    const int panels = panelsWith(m_layouts, layout->id);
    if (!confirm(tr("Delete layout"),
                 tr("Delete the layout \"%1\"? This cannot be undone.").arg(layout->name),
                 panels == 0 ? QString()
                 : panels == 1
                     ? tr("The panel that uses it follows the default layout then.")
                     : tr("The %1 panels that use it follow the default layout then.").arg(panels),
                 tr("Delete"), layout->name))
        return;
    const int row = m_list->currentRow();
    SessionLayoutSet set = m_layouts.set();
    set.remove(selected());
    m_layouts.change(set);
    const auto &left = m_layouts.set().layouts();
    showList(left[std::min(size_t(row), left.size() - 1)].id);
}

void SessionLayoutsDialog::reset()
{
    const SessionLayout *layout = current();
    if (!layout || !layout->isChanged())
        return;
    const QString id = layout->id;
    const int panels = panelsWith(m_layouts, id);
    if (!confirm(
            tr("Reset layout"),
            tr("Reset the layout \"%1\" to how it came? This cannot be undone.").arg(layout->name),
            panels == 0   ? QString()
            : panels == 1 ? tr("The panel that uses it changes too.")
                          : tr("The %1 panels that use it change too.").arg(panels),
            tr("Reset"), layout->name))
        return;
    SessionLayoutSet set = m_layouts.set();
    set.reset(id);
    m_layouts.change(set);
    showList(id);
}

void SessionLayoutsDialog::makeDefault()
{
    const QString id = selected();
    SessionLayoutSet set = m_layouts.set();
    set.setDefault(id);
    m_layouts.change(set);
    showList(id);
}

QString SessionLayoutsDialog::selected() const
{
    const QListWidgetItem *item = m_list->currentItem();
    return item ? item->data(Qt::UserRole).toString() : QString();
}

const SessionLayout *SessionLayoutsDialog::current() const
{
    return m_layouts.set().find(selected());
}

void SessionLayoutsDialog::showList(const QString &selected)
{
    {
        const QSignalBlocker quiet(m_list);
        const SessionLayoutSet &set = m_layouts.set();
        m_list->clear();
        for (const SessionLayout &layout : set.layouts()) {
            const bool isDefault = layout.id == set.standard().id;
            auto *item = new QListWidgetItem(
                isDefault ? tr("%1 (default)").arg(layout.name) : layout.name, m_list);
            item->setData(Qt::UserRole, layout.id);
            if (layout.id == selected)
                m_list->setCurrentItem(item);
        }
        if (!m_list->currentItem())
            m_list->setCurrentRow(0);
    }
    showSelected();
}

void SessionLayoutsDialog::showSelected()
{
    const SessionLayout *layout = current();
    if (!layout)
        return;
    const int panels = panelsWith(m_layouts, layout->id);
    QString use = panels == 0   ? tr("No panel uses this layout.")
                  : panels == 1 ? tr("1 panel uses this layout.")
                                : tr("%1 panels use this layout.").arg(panels);
    const bool isChanged = layout->isChanged();
    if (layout->isBuiltIn)
        use +=
            u' ' + (isChanged ? tr("It is built in, and you changed it.") : tr("It is built in."));
    m_use->setText(use);
    m_edit->setToolTip(layout->isBuiltIn ? tr("Change how sessions look")
                                         : tr("Change its name and how sessions look"));
    m_reset->setEnabled(isChanged);
    m_reset->setToolTip(isChanged ? tr("Give it the choices again that it came with")
                                  : tr("For a layout that is built in, once you changed it"));
    m_delete->setEnabled(!layout->isBuiltIn);
    m_delete->setToolTip(layout->isBuiltIn ? tr("A layout that is built in stays.")
                                           : tr("Panels that use it follow the default then."));
    m_makeDefault->setEnabled(layout->id != m_layouts.set().standard().id);
    m_preview->setLook(layout->look);
}

QString SessionLayoutsDialog::edit(SessionLayouts &layouts, const PillLooks &looks,
                                   const QString &selected, QWidget *parent)
{
    // The menu bar of macOS, or another window, can ask for it again.
    static QPointer<SessionLayoutsDialog> open;
    if (open) {
        open->raise();
        open->activateWindow();
        return {};
    }
    const SessionLayoutSet before = layouts.set();
    SessionLayoutsDialog dialog(layouts, selected, looks, parent);
    open = &dialog;
    dialog.exec();
    const QString last = dialog.selected();
    return before.find(last) ? QString() : last;
}

void SessionLayoutsDialog::editOne(SessionLayouts &layouts, const PillLooks &looks,
                                   const QString &id, QWidget *parent)
{
    const SessionLayout *layout = layouts.set().find(id);
    if (!layout)
        return;
    SessionLayoutDialog dialog(*layout, looks, layouts.set().rows(), panelsWith(layouts, id),
                               parent);
    if (dialog.exec() != QDialog::Accepted)
        return;
    SessionLayoutSet set = layouts.set();
    set.rename(id, dialog.layoutName());
    set.setLook(id, dialog.look());
    layouts.change(set);
}

} // namespace highraven
