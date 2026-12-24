#include "ui/sessions/SessionLayoutsDialog.h"

#include "ui/style/Card.h"
#include "ui/style/SwitchBox.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QScreen>
#include <QScrollArea>
#include <QSpinBox>
#include <QVBoxLayout>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

SessionLayoutsDialog::SessionLayoutsDialog(const SessionLayoutSet &set, const QString &selected,
                                           QWidget *parent)
    : QDialog(parent), m_set(set)
{
    setObjectName(u"sessionLayoutsDialog"_s);
    setWindowTitle(tr("Session Layouts"));

    auto *side = new QVBoxLayout;
    m_list = new QListWidget(this);
    m_list->setObjectName(u"layoutList"_s);
    m_list->setFixedWidth(200);
    side->addWidget(m_list, 1);
    addCommands(side);

    m_note = new QLabel(this);
    m_note->setObjectName(u"layoutNote"_s);
    m_note->setWordWrap(true);
    m_note->setForegroundRole(QPalette::PlaceholderText);
    auto *scroll = new QScrollArea(this);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *page = new QWidget;
    auto *column = new QVBoxLayout(page);
    column->setContentsMargins(0, 0, 8, 0);
    m_form = new CardForm(page);
    column->addWidget(m_form);
    column->addStretch(1);
    addChoices();
    scroll->setWidget(page);
    auto *content = new QVBoxLayout;
    content->addWidget(scroll, 1);
    content->addWidget(m_note);

    auto *both = new QHBoxLayout;
    both->addLayout(side);
    both->addLayout(content, 1);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *all = new QVBoxLayout(this);
    all->addLayout(both, 1);
    all->addWidget(buttons);

    connect(m_list, &QListWidget::currentItemChanged, this, &SessionLayoutsDialog::showSelected);
    showList(selected);
    // As high as all of it needs, where the screen has the room.
    constexpr int kWidth = 700;
    const int height = layout()->totalSizeHint().height() - scroll->sizeHint().height() +
                       column->totalSizeHint().height();
    resize(kWidth, std::min(height, screen()->availableGeometry().height() * 4 / 5));
}

void SessionLayoutsDialog::addCommands(QVBoxLayout *column)
{
    const auto add = [this, column](const QString &text, const QString &name, auto command) {
        auto *button = new QPushButton(text, this);
        button->setObjectName(name);
        button->setAutoDefault(false);
        connect(button, &QPushButton::clicked, this, command);
        column->addWidget(button);
        return button;
    };
    const auto rename = [this] {
        m_name->setFocus();
        m_name->selectAll();
    };
    add(tr("Add"), u"addLayout"_s, [this, rename] {
        showList(m_set.add(tr("New layout"), {}));
        rename();
    });
    add(tr("Duplicate"), u"duplicateLayout"_s, [this, rename] {
        showList(m_set.duplicate(selected()));
        rename();
    });
    m_delete = add(tr("Delete"), u"deleteLayout"_s, [this] {
        const int row = m_list->currentRow();
        m_set.remove(selected());
        const auto &left = m_set.layouts();
        showList(left[std::min(size_t(row), left.size() - 1)].id);
    });
    m_makeDefault = add(tr("Make Default"), u"makeDefaultLayout"_s, [this] {
        m_set.setDefault(selected());
        showList(selected());
    });
    m_makeDefault->setToolTip(tr("New session lists follow the default layout, and so do those "
                                 "that have chosen no other."));
}

void SessionLayoutsDialog::addChoices()
{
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

    addBox<SessionLook::Mark>(tr("State as"), u"stateLook"_s, &SessionLook::state,
                              {{tr("Label"), SessionLook::Mark::Label},
                               {tr("Coloured circle"), SessionLook::Mark::Symbol}});
    addBox<SessionLook::Mark>(tr("Status as"), u"statusLook"_s, &SessionLook::status,
                              {{tr("Label"), SessionLook::Mark::Label},
                               {tr("Coloured square"), SessionLook::Mark::Symbol}});
    addBox<SessionLook::Title>(tr("Session titles"), u"titlePlace"_s, &SessionLook::title,
                               {{tr("Beside the status"), SessionLook::Title::Beside},
                                {tr("On a line of its own"), SessionLook::Title::Below}});
    const std::vector<std::pair<QString, SessionLook::Field>> fields{
        {tr("Always"), SessionLook::Field::Always},
        {tr("When the sessions differ"), SessionLook::Field::WhenDifferent},
        {tr("As an icon"), SessionLook::Field::Icon},
        {tr("Hidden"), SessionLook::Field::Hidden}};
    addBox(tr("Project"), u"projectField"_s, &SessionLook::project, fields);
    addBox(tr("Account"), u"accountField"_s, &SessionLook::account, fields);
    addBox(tr("Agent"), u"agentField"_s, &SessionLook::agent, fields);
    addBox(tr("Machine"), u"machineField"_s, &SessionLook::machine, fields);
    addBox<SessionLook::Progress>(tr("Progress"), u"progress"_s, &SessionLook::progress,
                                  {{tr("Bar and step"), SessionLook::Progress::Bar},
                                   {tr("Count beside the title"), SessionLook::Progress::Count},
                                   {tr("Hidden"), SessionLook::Progress::Hidden}})
        ->setToolTip(tr("How far a session is and the step it works on, from its list of tasks or "
                        "from /highraven-progress."));
    addSwitch(tr("Show summaries"), u"summaries"_s, {}, &SessionLook::summary);
    auto *repositories = addBox<SessionLook::Repositories>(
        tr("Repositories and branches"), u"repositories"_s, &SessionLook::repositories,
        {{tr("All"), SessionLook::Repositories::All},
         {tr("At most"), SessionLook::Repositories::AtMost},
         {tr("Hidden"), SessionLook::Repositories::Hidden}});
    addMostRepositories(repositories);
    addBox<SessionLook::Pulls>(tr("Pull requests"), u"pulls"_s, &SessionLook::pulls,
                               {{tr("All"), SessionLook::Pulls::All},
                                {tr("Only with a problem"), SessionLook::Pulls::Problems},
                                {tr("Hidden"), SessionLook::Pulls::Hidden}})
        ->setToolTip(tr("A problem is a conflict, a request for changes, or a failed check. "
                        "Without the repositories and branches, the pull requests are beside the "
                        "session's title."));
    addBox<SessionLook::Checks>(tr("Checks"), u"checks"_s, &SessionLook::checks,
                                {{tr("Always"), SessionLook::Checks::Always},
                                 {tr("Unless all passed"), SessionLook::Checks::UnlessPassed},
                                 {tr("Hidden"), SessionLook::Checks::Hidden}});
    addBox<SessionLook::Context>(tr("Context size"), u"context"_s, &SessionLook::context,
                                 {{tr("Number and bar"), SessionLook::Context::Bar},
                                  {tr("Number"), SessionLook::Context::Number},
                                  {tr("Number, only from 80%"), SessionLook::Context::From80},
                                  {tr("Hidden"), SessionLook::Context::Hidden}});
    addSwitch(tr("Show the working time"), u"workingTime"_s, {}, &SessionLook::workingTime);
    addSwitch(tr("Show the last activity"), u"lastActivity"_s, {}, &SessionLook::lastActivity);
    addBox<SessionLook::Spacing>(tr("Space between rows"), u"spacing"_s, &SessionLook::spacing,
                                 {{tr("Small"), SessionLook::Spacing::Tight},
                                  {tr("Medium"), SessionLook::Spacing::Medium},
                                  {tr("Large"), SessionLook::Spacing::Wide}});
    addSwitch(tr("Highlight the session that was active last"), u"highlightsLatest"_s,
              tr("In each group. A list sorted by last activity has no need for it, and never "
                 "shows it."),
              &SessionLook::highlightsLatest);
    addSwitch(tr("Stripes: shade every other row"), u"stripes"_s, {}, &SessionLook::stripes);
}

void SessionLayoutsDialog::addSwitch(const QString &text, const QString &name,
                                     const QString &toolTip, bool SessionLook::*choice)
{
    auto *box = new SwitchBox(text, m_form);
    box->setObjectName(name);
    box->setToolTip(toolTip);
    m_form->addRow(box);
    m_fields.push_back([=](const SessionLook &look) { box->setChecked(look.*choice); });
    connect(box, &QCheckBox::toggled, this,
            [=, this](bool isOn) { change([=](SessionLook &look) { look.*choice = isOn; }); });
}

template <typename Choice>
QComboBox *SessionLayoutsDialog::addBox(const QString &title, const QString &name,
                                        Choice SessionLook::*choice,
                                        const std::vector<std::pair<QString, Choice>> &values)
{
    auto *box = new QComboBox(m_form);
    box->setObjectName(name);
    box->setAttribute(Qt::WA_LayoutUsesWidgetRect);
    box->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    for (const auto &[text, value] : values)
        box->addItem(text, int(value));
    m_form->addRow(title, box);
    m_fields.push_back(
        [=](const SessionLook &look) { box->setCurrentIndex(box->findData(int(look.*choice))); });
    connect(box, &QComboBox::currentIndexChanged, this, [=, this] {
        change([=](SessionLook &look) { look.*choice = Choice(box->currentData().toInt()); });
    });
    return box;
}

void SessionLayoutsDialog::addMostRepositories(QComboBox *choice)
{
    auto *most = new QSpinBox(m_form);
    most->setObjectName(u"mostRepositories"_s);
    most->setAttribute(Qt::WA_LayoutUsesWidgetRect);
    most->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    most->setRange(1, SessionLook::kMostRepositories);
    most->setToolTip(tr("Those with a problem come first. The last line says how many more there "
                        "are."));
    m_form->addRow(tr("Number of them"), most);
    m_fields.push_back([=](const SessionLook &look) {
        most->setValue(look.mostRepositories);
        most->setEnabled(look.repositories == SessionLook::Repositories::AtMost);
    });
    connect(most, &QSpinBox::valueChanged, this, [this](int number) {
        change([number](SessionLook &look) { look.mostRepositories = number; });
    });
    connect(choice, &QComboBox::currentIndexChanged, most, [=] {
        most->setEnabled(SessionLook::Repositories(choice->currentData().toInt()) ==
                         SessionLook::Repositories::AtMost);
    });
}

void SessionLayoutsDialog::change(const std::function<void(SessionLook &)> &how)
{
    const SessionLayout *layout = m_set.find(selected());
    if (m_isShowing || !layout)
        return;
    SessionLook look = layout->look;
    how(look);
    m_set.setLook(layout->id, look);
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
    m_form->setEnabled(!layout->isBuiltIn);
    m_delete->setEnabled(!layout->isBuiltIn);
    m_makeDefault->setEnabled(layout->id != m_set.standard().id);
    m_note->setText(layout->isBuiltIn
                        ? tr("This layout is built in and cannot be changed. Duplicate it to make "
                             "one of your own.")
                        : tr("A change shows in every session list that uses this layout."));
}

QString SessionLayoutsDialog::edit(SessionLayouts &layouts, const QString &selected,
                                   QWidget *parent)
{
    const SessionLayoutSet before = layouts.set();
    SessionLayoutsDialog dialog(before, selected, parent);
    if (dialog.exec() != QDialog::Accepted)
        return {};
    layouts.change(dialog.set());
    const QString last = dialog.selected();
    return before.find(last) ? QString() : last;
}

} // namespace highraven
