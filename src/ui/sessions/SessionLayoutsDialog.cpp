#include "ui/sessions/SessionLayoutsDialog.h"

#include "dialogs/DialogParts.h"
#include "ui/sessions/LayoutPreview.h"
#include "ui/style/Card.h"
#include "ui/style/SwitchBox.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPointer>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QScreen>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QVBoxLayout>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kChoicesWidth = 388;
constexpr QSize kSize{1320, 740}; // where the screen has the room

} // namespace

SessionLayoutsDialog::SessionLayoutsDialog(const SessionLayoutSet &set, const QString &selected,
                                           const PillLooks &looks, const QStringList &lists,
                                           QWidget *parent)
    : QDialog(parent), m_set(set), m_lists(lists)
{
    setObjectName(u"sessionLayoutsDialog"_s);
    setWindowTitle(tr("Session Layouts"));

    auto *side = new QWidget(this);
    side->setFixedWidth(kChoicesWidth);
    auto *column = new QVBoxLayout(side);
    column->setContentsMargins(0, 0, 0, 0);
    column->addLayout(makeList());
    m_use = dialogs::makeText(this, u"layoutUse"_s);
    m_use->setForegroundRole(QPalette::PlaceholderText);
    m_use->setToolTip(tr("On all dashboards of this computer, open or not. Panels that follow the "
                         "default count for the default."));
    column->addWidget(m_use);
    column->addWidget(makeBuiltInNote());
    column->addWidget(makeChoices(), 1);
    m_preview = new LayoutPreview(looks, this);

    auto *both = new QHBoxLayout;
    both->setSpacing(12);
    both->addWidget(side);
    both->addWidget(m_preview, 1);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *all = new QVBoxLayout(this);
    all->addLayout(both, 1);
    all->addWidget(buttons);

    connect(m_list, &QListWidget::currentItemChanged, this, &SessionLayoutsDialog::showSelected);
    showList(selected);
    const QSize room = screen()->availableGeometry().size();
    resize(kSize.boundedTo({room.width() * 95 / 100, room.height() * 9 / 10}));
}

QBoxLayout *SessionLayoutsDialog::makeList()
{
    m_list = new QListWidget(this);
    m_list->setObjectName(u"layoutList"_s);
    m_list->setAccessibleName(tr("Session layouts"));
    // As high as the commands beside it.
    m_list->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);

    auto *commands = new QVBoxLayout;
    const auto command = [this, commands](const QString &text, const QString &name, auto does) {
        auto *button = new QPushButton(text, this);
        button->setObjectName(name);
        button->setAutoDefault(false);
        connect(button, &QPushButton::clicked, this, does);
        commands->addWidget(button);
        return button;
    };
    command(tr("Add"), u"addLayout"_s, &SessionLayoutsDialog::add);
    command(tr("Duplicate"), u"duplicateLayout"_s, &SessionLayoutsDialog::duplicate);
    m_delete = command(tr("Delete"), u"deleteLayout"_s, &SessionLayoutsDialog::remove);
    m_delete->setToolTip(tr("Panels that use it follow the default layout then."));
    m_makeDefault = command(tr("Make Default"), u"makeDefaultLayout"_s, [this] {
        m_set.setDefault(selected());
        showList(selected());
    });
    m_makeDefault->setToolTip(tr("New session lists follow the default layout, and so do those "
                                 "that have chosen no other."));
    commands->addStretch(1);

    auto *row = new QHBoxLayout;
    row->addWidget(m_list, 1);
    row->addLayout(commands);
    return row;
}

Card *SessionLayoutsDialog::makeBuiltInNote()
{
    m_builtIn = new Card(this);
    m_builtIn->setObjectName(u"builtInNote"_s);
    m_builtIn->setTint(palette().color(QPalette::Active, QPalette::Accent));
    m_builtInText = dialogs::makeText(m_builtIn, u"builtInText"_s);
    auto *button = new QPushButton(tr("Duplicate to Change"), m_builtIn);
    button->setObjectName(u"duplicateBuiltIn"_s);
    button->setAutoDefault(false);
    connect(button, &QPushButton::clicked, this, &SessionLayoutsDialog::duplicate);
    auto *row = new QHBoxLayout(m_builtIn);
    row->setContentsMargins(14, 8, 10, 8);
    row->addWidget(m_builtInText, 1);
    row->addWidget(button);
    return m_builtIn;
}

QWidget *SessionLayoutsDialog::makeChoices()
{
    auto *scroll = new QScrollArea(this);
    scroll->setObjectName(u"layoutChoicesArea"_s);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_choices = new QWidget;
    m_choices->setObjectName(u"layoutChoices"_s);
    m_groups = new QVBoxLayout(m_choices);
    m_groups->setContentsMargins(0, 0, 8, 0);

    addGroup({});
    m_name = new QLineEdit(m_form);
    m_name->setObjectName(u"layoutName"_s);
    m_form->addRow(tr("Name"), m_name);
    // One that another layout has gets a number, which shows once the field is left.
    connect(m_name, &QLineEdit::textEdited, this, [this](const QString &name) {
        m_set.rename(selected(), name);
        if (const SessionLayout *layout = m_set.find(selected()))
            m_list->currentItem()->setText(titleOf(*layout));
    });
    connect(m_name, &QLineEdit::editingFinished, this, &SessionLayoutsDialog::showSelected);

    addGroup(tr("State and title"));
    addBox<SessionLook::Mark>(tr("State"), u"stateLook"_s, &SessionLook::state,
                              {{tr("Label"), SessionLook::Mark::Label},
                               {tr("Coloured circle"), SessionLook::Mark::Symbol}});
    addBox<SessionLook::Mark>(tr("Status"), u"statusLook"_s, &SessionLook::status,
                              {{tr("Label"), SessionLook::Mark::Label},
                               {tr("Coloured square"), SessionLook::Mark::Symbol}});
    addBox<SessionLook::Title>(tr("Title"), u"titlePlace"_s, &SessionLook::title,
                               {{tr("Beside the status"), SessionLook::Title::Beside},
                                {tr("On a line of its own"), SessionLook::Title::Below}});

    addGroup(tr("Pills"));
    const std::vector<std::pair<QString, SessionLook::Field>> fields{
        {tr("Always"), SessionLook::Field::Always},
        {tr("When the sessions differ"), SessionLook::Field::WhenDifferent},
        {tr("As an icon"), SessionLook::Field::Icon},
        {tr("Hidden"), SessionLook::Field::Hidden}};
    addBox(tr("Project"), u"projectField"_s, &SessionLook::project, fields);
    addBox(tr("Account"), u"accountField"_s, &SessionLook::account, fields);
    addBox(tr("Agent"), u"agentField"_s, &SessionLook::agent, fields);
    addBox(tr("Machine"), u"machineField"_s, &SessionLook::machine, fields);

    addGroup(tr("Work"));
    addBox<SessionLook::Progress>(tr("Progress"), u"progress"_s, &SessionLook::progress,
                                  {{tr("Bar and step"), SessionLook::Progress::Bar},
                                   {tr("Count beside the title"), SessionLook::Progress::Count},
                                   {tr("Hidden"), SessionLook::Progress::Hidden}})
        ->setToolTip(tr("How far a session is and the step it works on, from its list of tasks or "
                        "from /highraven-progress."));
    addSwitch(tr("Show the summary"), u"summaries"_s, {}, &SessionLook::summary);

    addGroup(tr("Branches and pull requests"));
    addBranches();

    addGroup(tr("Numbers"));
    addBox<SessionLook::Context>(tr("Context size"), u"context"_s, &SessionLook::context,
                                 {{tr("Number and bar"), SessionLook::Context::Bar},
                                  {tr("Number"), SessionLook::Context::Number},
                                  {tr("Number, only from 80%"), SessionLook::Context::From80},
                                  {tr("Hidden"), SessionLook::Context::Hidden}});
    addSwitch(tr("Show the working time"), u"workingTime"_s, {}, &SessionLook::workingTime);
    addSwitch(tr("Show the last activity"), u"lastActivity"_s, {}, &SessionLook::lastActivity);

    addGroup(tr("Rows"));
    addBox<SessionLook::Spacing>(tr("Space"), u"spacing"_s, &SessionLook::spacing,
                                 {{tr("Small"), SessionLook::Spacing::Tight},
                                  {tr("Medium"), SessionLook::Spacing::Medium},
                                  {tr("Large"), SessionLook::Spacing::Wide}});
    addSwitch(tr("Highlight the last active session"), u"highlightsLatest"_s,
              tr("In each group. A list sorted by last activity has no need for it, and never "
                 "shows it."),
              &SessionLook::highlightsLatest);
    addSwitch(tr("Shade every other row"), u"stripes"_s, {}, &SessionLook::stripes);
    m_groups->addStretch(1);
    scroll->setWidget(m_choices);
    return scroll;
}

void SessionLayoutsDialog::addGroup(const QString &heading)
{
    if (!heading.isEmpty()) {
        m_groups->addSpacing(6);
        m_groups->addWidget(Card::makeHeading(heading, m_choices));
    }
    m_form = new CardForm(m_choices);
    m_form->setAccessibleName(heading);
    m_groups->addWidget(m_form);
}

void SessionLayoutsDialog::addSwitch(const QString &text, const QString &name,
                                     const QString &toolTip, bool SessionLook::*choice)
{
    auto *box = new SwitchBox(text, m_form);
    box->setObjectName(name);
    box->setAttribute(Qt::WA_LayoutUsesWidgetRect); // in line with the names
    box->setToolTip(toolTip);
    m_form->addRow(box);
    m_fields.push_back([=](const SessionLook &look) { box->setChecked(look.*choice); });
    connect(box, &QCheckBox::toggled, this,
            [=, this](bool isOn) { change([=](SessionLook &look) { look.*choice = isOn; }); });
}

template <typename Choice>
QComboBox *SessionLayoutsDialog::makeBox(const QString &name, Choice SessionLook::*choice,
                                         const std::vector<std::pair<QString, Choice>> &values)
{
    auto *box = new QComboBox(m_form);
    box->setObjectName(name);
    box->setAttribute(Qt::WA_LayoutUsesWidgetRect);
    box->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    box->setFocusPolicy(Qt::StrongFocus);
    box->installEventFilter(this);
    for (const auto &[text, value] : values)
        box->addItem(text, int(value));
    m_fields.push_back(
        [=](const SessionLook &look) { box->setCurrentIndex(box->findData(int(look.*choice))); });
    connect(box, &QComboBox::currentIndexChanged, this, [=, this] {
        change([=](SessionLook &look) { look.*choice = Choice(box->currentData().toInt()); });
    });
    return box;
}

template <typename Choice>
QComboBox *SessionLayoutsDialog::addBox(const QString &title, const QString &name,
                                        Choice SessionLook::*choice,
                                        const std::vector<std::pair<QString, Choice>> &values)
{
    QComboBox *box = makeBox(name, choice, values);
    m_form->addRow(title, box);
    return box;
}

void SessionLayoutsDialog::addBranches()
{
    using Repositories = SessionLook::Repositories;
    using Pulls = SessionLook::Pulls;
    using Checks = SessionLook::Checks;
    auto *both = new QWidget(m_form);
    QComboBox *repositories = makeBox<Repositories>(u"repositories"_s, &SessionLook::repositories,
                                                    {{tr("All"), Repositories::All},
                                                     {tr("At most"), Repositories::AtMost},
                                                     {tr("Hidden"), Repositories::Hidden}});
    auto *most = new QSpinBox(both);
    most->setObjectName(u"mostRepositories"_s);
    most->setAccessibleName(tr("The most branches"));
    most->setAttribute(Qt::WA_LayoutUsesWidgetRect);
    most->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    most->setFocusPolicy(Qt::StrongFocus);
    most->installEventFilter(this);
    most->setRange(1, SessionLook::kMostRepositories);
    most->setToolTip(tr("Those with a problem come first. The last line says how many more there "
                        "are."));
    m_fields.push_back([=](const SessionLook &look) { most->setValue(look.mostRepositories); });
    connect(most, &QSpinBox::valueChanged, this, [this](int number) {
        change([number](SessionLook &look) { look.mostRepositories = number; });
    });
    onlyWhen(most, nullptr,
             [](const SessionLook &look) { return look.repositories == Repositories::AtMost; });
    auto *row = new QHBoxLayout(both);
    row->setContentsMargins(0, 0, 0, 0);
    row->addWidget(repositories);
    row->addWidget(most);
    row->addStretch(1);
    both->setFocusProxy(repositories);
    m_form->addRow(tr("Branches"), both);

    addBox<Pulls>(tr("Pull requests"), u"pulls"_s, &SessionLook::pulls,
                  {{tr("All"), Pulls::All},
                   {tr("Only with a problem"), Pulls::Problems},
                   {tr("Hidden"), Pulls::Hidden}})
        ->setToolTip(tr("A problem is a conflict, a request for changes, or a failed check. "
                        "Without the branches, the pull requests are beside the session's title."));
    QComboBox *checks = makeBox<Checks>(u"checks"_s, &SessionLook::checks,
                                        {{tr("Always"), Checks::Always},
                                         {tr("Unless all passed"), Checks::UnlessPassed},
                                         {tr("Hidden"), Checks::Hidden}});
    onlyWhen(checks, m_form->addRow(tr("Checks"), checks),
             [](const SessionLook &look) { return look.pulls != Pulls::Hidden; });
}

void SessionLayoutsDialog::onlyWhen(QWidget *field, QLabel *label,
                                    std::function<bool(const SessionLook &)> hasEffect)
{
    m_effects.push_back([field, label, hasEffect = std::move(hasEffect)](const SessionLook &look) {
        const bool isOn = hasEffect(look);
        field->setEnabled(isOn);
        if (label)
            label->setEnabled(isOn);
    });
}

// The wheel over a field scrolls the choices, unless the user is in the field: on Windows and Linux
// it would else change whatever comes under the mouse.
bool SessionLayoutsDialog::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::Wheel) {
        const auto *field = qobject_cast<QWidget *>(watched);
        if (field && !field->hasFocus()) {
            event->ignore();
            return true;
        }
    }
    return QDialog::eventFilter(watched, event);
}

void SessionLayoutsDialog::change(const std::function<void(SessionLook &)> &how)
{
    const SessionLayout *layout = m_set.find(selected());
    if (m_isShowing || !layout)
        return;
    SessionLook look = layout->look;
    how(look);
    m_set.setLook(layout->id, look);
    showLook(m_set.find(selected())->look);
}

void SessionLayoutsDialog::add()
{
    showList(m_set.add(tr("New layout"), {}));
    m_name->setFocus();
    m_name->selectAll();
}

void SessionLayoutsDialog::duplicate()
{
    showList(m_set.duplicate(selected()));
    m_name->setFocus();
    m_name->selectAll();
}

void SessionLayoutsDialog::remove()
{
    const int row = m_list->currentRow();
    m_set.remove(selected());
    const auto &left = m_set.layouts();
    showList(left[std::min(size_t(row), left.size() - 1)].id);
}

QString SessionLayoutsDialog::selected() const
{
    const QListWidgetItem *item = m_list->currentItem();
    return item ? item->data(Qt::UserRole).toString() : QString();
}

QString SessionLayoutsDialog::titleOf(const SessionLayout &layout) const
{
    return layout.id == m_set.standard().id ? tr("%1 (default)").arg(layout.name) : layout.name;
}

void SessionLayoutsDialog::showList(const QString &selected)
{
    {
        const QSignalBlocker quiet(m_list);
        m_list->clear();
        for (const SessionLayout &layout : m_set.layouts()) {
            auto *item = new QListWidgetItem(titleOf(layout), m_list);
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
    const SessionLayout *layout = m_set.find(selected());
    if (!layout)
        return;
    const QScopedValueRollback showing(m_isShowing, true);
    m_name->setText(layout->name);
    for (const auto &show : m_fields)
        show(layout->look);
    m_builtInText->setText(tr("%1 is built in and cannot be changed.").arg(layout->name));
    m_builtIn->setVisible(layout->isBuiltIn);
    m_choices->setEnabled(!layout->isBuiltIn);
    m_delete->setEnabled(!layout->isBuiltIn);
    m_makeDefault->setEnabled(layout->id != m_set.standard().id);
    showUse();
    showLook(layout->look);
}

// As it is with what was changed here: a list whose layout was deleted follows the default.
void SessionLayoutsDialog::showUse()
{
    const auto count = std::ranges::count_if(
        m_lists, [this](const QString &chosen) { return m_set.used(chosen).id == selected(); });
    m_use->setText(
        count == 0   ? tr("No panel uses this layout.")
        : count == 1 ? tr("1 panel uses this layout.")
                     : tr("%1 panels use this layout. A change shows in all of them.").arg(count));
}

void SessionLayoutsDialog::showLook(const SessionLook &look)
{
    for (const auto &enable : m_effects)
        enable(look);
    m_preview->setLook(look);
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
    SessionLayoutsDialog dialog(before, selected, looks, layouts.chosenByLists(), parent);
    open = &dialog;
    if (dialog.exec() != QDialog::Accepted)
        return {};
    layouts.change(dialog.set());
    const QString last = dialog.selected();
    return before.find(last) ? QString() : last;
}

} // namespace highraven
