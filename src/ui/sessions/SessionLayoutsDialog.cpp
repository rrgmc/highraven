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
    m_form = new CardForm(this);
    addChoices();
    auto *content = new QVBoxLayout;
    content->addWidget(m_form);
    content->addWidget(m_note);
    content->addStretch(1);

    auto *both = new QHBoxLayout;
    both->addLayout(side);
    both->addLayout(content, 1);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    auto *column = new QVBoxLayout(this);
    column->addLayout(both, 1);
    column->addWidget(buttons);

    connect(m_list, &QListWidget::currentItemChanged, this, &SessionLayoutsDialog::showSelected);
    showList(selected);
    constexpr int kWidth = 680;
    resize(kWidth, layout()->hasHeightForWidth() ? layout()->totalHeightForWidth(kWidth)
                                                 : layout()->totalSizeHint().height());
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
    addSwitch(tr("Show the progress of sessions"), u"tasks"_s,
              tr("How far a session is and the step it works on, from its list of tasks or from "
                 "/highraven-progress."),
              &SessionLook::progress, SessionLook::Progress::Bar, SessionLook::Progress::Hidden);
    addSwitch(tr("Show summaries"), u"summaries"_s, {}, &SessionLook::summary, true, false);
    addSwitch(tr("Show repositories and branches"), u"repositories"_s, {},
              &SessionLook::repositories, SessionLook::Repositories::All,
              SessionLook::Repositories::Hidden);
    addSwitch(tr("Show pull requests and checks"), u"pulls"_s,
              tr("Without the repositories and branches, they are beside the session's title."),
              &SessionLook::pulls, SessionLook::Pulls::All, SessionLook::Pulls::Hidden);
    addSwitch(tr("Show the context size"), u"context"_s, {}, &SessionLook::context,
              SessionLook::Context::Bar, SessionLook::Context::Hidden);
    addSwitch(tr("Show the working time and the last activity"), u"times"_s, {},
              &SessionLook::times, true, false);
    addSwitch(tr("Highlight the session that was active last"), u"highlightsLatest"_s,
              tr("In each group. A list sorted by last activity has no need for it, and never "
                 "shows it."),
              &SessionLook::highlightsLatest, true, false);
    addSwitch(tr("Stripes: shade every other row"), u"stripes"_s, {}, &SessionLook::stripes, true,
              false);
}

template <typename Choice>
void SessionLayoutsDialog::addSwitch(const QString &text, const QString &name,
                                     const QString &toolTip, Choice SessionLook::*choice, Choice on,
                                     Choice off)
{
    auto *box = new SwitchBox(text, m_form);
    box->setObjectName(name);
    box->setToolTip(toolTip);
    m_form->addRow(box);
    m_fields.push_back([=](const SessionLook &look) { box->setChecked(look.*choice == on); });
    connect(box, &QCheckBox::toggled, this, [=, this](bool isOn) {
        change([=](SessionLook &look) { look.*choice = isOn ? on : off; });
    });
}

template <typename Choice>
void SessionLayoutsDialog::addBox(const QString &title, const QString &name,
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
