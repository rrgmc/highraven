#include "ui/sessions/SessionLayoutDialog.h"

#include "mirante/look/Card.h"
#include "mirante/look/SwitchBox.h"
#include "ui/data/SessionLayouts.h"
#include "ui/rows/SessionLines.h"
#include "ui/sessions/LayoutPreview.h"

#include <QButtonGroup>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QEvent>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QVBoxLayout>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kNameWidth = 280;
constexpr QSize kSize{1060, 772}; // where the screen has the room: the preview's wide form fits

} // namespace

SessionLayoutDialog::SessionLayoutDialog(const SessionLayout &layout, const PillLooks &looks,
                                         const RowsLook &rows, int panels, QWidget *parent)
    : QDialog(parent), m_look(layout.look)
{
    setObjectName(u"sessionLayoutDialog"_s);
    setWindowTitle(tr("Session Layout"));

    m_name = new QLineEdit(layout.name, this);
    m_name->setObjectName(u"layoutName"_s);
    m_name->setFixedWidth(kNameWidth);
    m_name->setEnabled(!layout.isBuiltIn);
    m_name->setToolTip(layout.isBuiltIn ? tr("A layout that is built in keeps its name.")
                                        : tr("One that another layout has gets a number."));
    auto *title = new QLabel(tr("Name"), this);
    title->setBuddy(m_name);
    auto *use = new QLabel(this);
    use->setObjectName(u"layoutUse"_s);
    use->setForegroundRole(QPalette::PlaceholderText);
    if (panels > 0)
        use->setText(
            panels == 1
                ? tr("1 panel uses this layout.")
                : tr("%1 panels use this layout. A change shows in all of them.").arg(panels));
    auto *head = new QHBoxLayout;
    head->setSpacing(8);
    head->addWidget(title);
    head->addWidget(m_name);
    head->addSpacing(8);
    head->addWidget(use, 1);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    QPushButton *ok = buttons->button(QDialogButtonBox::Ok);
    connect(m_name, &QLineEdit::textChanged, ok,
            [this, ok] { ok->setEnabled(!layoutName().isEmpty()); });

    m_preview = new LayoutPreview(looks, rows, this);
    auto *both = new QHBoxLayout;
    both->setSpacing(14);
    both->addWidget(makeChoices());
    both->addWidget(m_preview, 1);
    auto *all = new QVBoxLayout(this);
    all->setSpacing(10);
    all->addLayout(head);
    all->addLayout(both, 1);
    all->addWidget(buttons);

    showLook();
    if (m_name->isEnabled()) {
        m_name->selectAll();
        m_name->setFocus();
    }
    const QSize room = screen()->availableGeometry().size();
    // A look with more columns has a wider preview.
    const QSize size = kSize + QSize(LayoutPreview::wideFrom(m_look) - sessionlines::kWideFrom, 0);
    resize(size.boundedTo({room.width() * 95 / 100, room.height() * 9 / 10}));
}

QString SessionLayoutDialog::layoutName() const
{
    return m_name->text().simplified();
}

QWidget *SessionLayoutDialog::makeChoices()
{
    auto *scroll = new QScrollArea(this);
    scroll->setObjectName(u"layoutChoices"_s);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setFocusPolicy(Qt::NoFocus);
    m_page = new QWidget(scroll);
    auto *groups = new QVBoxLayout(m_page);
    groups->setContentsMargins(0, 0, 0, 0);
    groups->setSpacing(10);

    using Status = SessionLook::Status;
    using Title = SessionLook::Title;
    addGroup(tr("Status and title"));
    addBox<Status>(tr("Status"), u"statusLook"_s, &SessionLook::status,
                   {{tr("Label"), Status::Label},
                    {tr("Colored circle"), Status::Symbol},
                    {tr("Circle and label"), Status::SymbolAndLabel}});
    addBox<Title>(tr("Title"), u"titlePlace"_s, &SessionLook::title,
                  {{tr("Beside the status"), Title::Beside}, {tr("On its own line"), Title::Below}})
        ->setToolTip(tr("On its own line, the title is under the status and the pills. Of a "
                        "circle and a label, the circle is before the title then."));

    addGroup(tr("Pills"));
    addPills();
    addBox<SessionLook::Pills>(tr("Place"), u"pillsPlace"_s, &SessionLook::pills,
                               {{tr("At the right"), SessionLook::Pills::Right},
                                {tr("At the left"), SessionLook::Pills::Left}})
        ->setToolTip(tr("At the left they follow the title, or the status where the title is on a "
                        "line of its own."));
    using ProjectPlace = SessionLook::ProjectPlace;
    addBox<ProjectPlace>(tr("Project's place"), u"projectPlace"_s, &SessionLook::projectPlace,
                         {{tr("With the other pills"), ProjectPlace::Pills},
                          {tr("Also a picture at the left"), ProjectPlace::Picture},
                          {tr("After the title"), ProjectPlace::AfterTitle}})
        ->setToolTip(tr("The picture is the icon of the project's pill, or its initials, as in "
                        "notifications. It shows also when the pill is hidden. After the title, "
                        "the project has no pill, but its icon and name without an outline."));

    using Progress = SessionLook::Progress;
    using Branches = SessionLook::Branches;
    using Pulls = SessionLook::Pulls;
    using Context = SessionLook::Context;
    addGroup(tr("Work"));
    addBox<Progress>(tr("Progress"), u"progress"_s, &SessionLook::progress,
                     {{tr("On a line of its own"), Progress::Line},
                      {tr("Bar and numbers in the first line"), Progress::Numbers},
                      {tr("Only the count"), Progress::Count},
                      {tr("Hidden"), Progress::Hidden}})
        ->setToolTip(tr("How far a session is and the step it works on, from its list of tasks or "
                        "from /highraven-progress. The bar and the numbers can be at the right "
                        "of the first line, and the step is then on a line under the title. A "
                        "narrow list has all of it on that line. Only the count is beside the "
                        "title."));
    m_withoutText =
        addSwitch(tr("Without text"), u"progressWithoutText"_s, &SessionLook::progressWithoutText);
    m_withoutText->setToolTip(tr("Only the bar, the count or the percentage, and the time left. "
                                 "The tooltip in the list has the step."));
    m_wideBars = addSwitch(tr("Wide progress bars"), u"wideBars"_s, &SessionLook::wideBars);
    m_wideBars->setToolTip(
        tr("The bars are longer, and all in a list are as wide as each other. With "
           "the text on their line they take up to half of it."));
    addBox<Branches>(tr("Branches"), u"branches"_s, &SessionLook::branches,
                     {{tr("All"), Branches::All},
                      {tr("Up to 1"), Branches::UpTo1},
                      {tr("Up to 2"), Branches::UpTo2},
                      {tr("Up to 3"), Branches::UpTo3},
                      {tr("Up to 5"), Branches::UpTo5},
                      {tr("Hidden"), Branches::Hidden}})
        ->setToolTip(tr("With a limit, those with a problem come first, and the last line says how "
                        "many more there are."));
    addBox<Pulls>(tr("Pull requests"), u"pulls"_s, &SessionLook::pulls,
                  {{tr("With their checks"), Pulls::All},
                   {tr("With checks unless all passed"), Pulls::ChecksUnlessPassed},
                   {tr("Only with a problem"), Pulls::Problems},
                   {tr("Summary in one line"), Pulls::Summary},
                   {tr("Hidden"), Pulls::Hidden}})
        ->setToolTip(tr("A problem is a conflict, a request for changes, or a failed check. "
                        "Without the branches, the pull requests are beside the session's title. "
                        "The summary counts them on a line of its own, with all their checks in "
                        "one bar."));
    addBox<Context>(tr("Context size"), u"context"_s, &SessionLook::context,
                    {{tr("Always"), Context::Pie},
                     {tr("Only from 80%"), Context::From80},
                     {tr("Hidden"), Context::Hidden}})
        ->setToolTip(tr("How full the context window is. The tooltip in the list has the tokens."));

    addGroup(tr("Rows"));
    addSwitch(tr("Summary"), u"summaries"_s, &SessionLook::summary);
    addSwitch(tr("Last activity"), u"lastActivity"_s, &SessionLook::lastActivity);
    addSwitch(tr("Working time"), u"workingTime"_s, &SessionLook::workingTime);
    addSwitch(tr("Same height for all sessions"), u"equalHeights"_s, &SessionLook::equalHeights)
        ->setToolTip(tr("Every session in a list is as high as the highest one. The line of a "
                        "question and those of branches do not count for that, so a session with "
                        "them can be higher."));
    groups->addStretch(1);

    int widest = 0;
    for (const QLabel *name : m_names)
        widest = std::max(widest, name->sizeHint().width());
    for (QLabel *name : m_names)
        name->setMinimumWidth(widest);
    scroll->setWidget(m_page);
    // The scroll bar has a place of its own, so that it covers nothing where the window is low.
    scroll->setFixedWidth(m_page->sizeHint().width() +
                          scroll->verticalScrollBar()->sizeHint().width());
    return scroll;
}

void SessionLayoutDialog::addGroup(const QString &heading)
{
    auto *column = new QVBoxLayout;
    column->setSpacing(4);
    column->addWidget(mirante::Card::makeHeading(heading, m_page));
    auto *card = new mirante::Card(m_page);
    card->setAccessibleName(heading);
    m_form = new QFormLayout(card);
    m_form->setContentsMargins(12, 8, 12, 8);
    m_form->setHorizontalSpacing(10);
    m_form->setVerticalSpacing(6);
    // The same on every system, whose styles differ in this.
    m_form->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_form->setFormAlignment(Qt::AlignLeft | Qt::AlignTop);
    m_form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    m_form->setRowWrapPolicy(QFormLayout::DontWrapRows);
    column->addWidget(card);
    qobject_cast<QVBoxLayout *>(m_page->layout())->addLayout(column);
}

QLabel *SessionLayoutDialog::makeName(const QString &text)
{
    auto *name = new QLabel(text, m_page);
    m_names.push_back(name);
    return name;
}

mirante::SwitchBox *SessionLayoutDialog::addSwitch(const QString &text, const QString &name,
                                                   bool SessionLook::*choice)
{
    auto *box = new mirante::SwitchBox(text, m_page);
    box->setObjectName(name);
    box->setAttribute(Qt::WA_LayoutUsesWidgetRect); // in line with the names
    box->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    box->setChecked(m_look.*choice);
    m_form->addRow(box);
    connect(box, &QCheckBox::toggled, this, [=, this](bool isOn) {
        m_look.*choice = isOn;
        showLook();
    });
    return box;
}

template <typename Choice>
QComboBox *SessionLayoutDialog::addBox(const QString &title, const QString &name,
                                       Choice SessionLook::*choice,
                                       const std::vector<std::pair<QString, Choice>> &values)
{
    auto *box = new QComboBox(m_page);
    box->setObjectName(name);
    box->setAttribute(Qt::WA_LayoutUsesWidgetRect);
    box->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    box->setFocusPolicy(Qt::StrongFocus);
    box->installEventFilter(this);
    for (const auto &[text, value] : values)
        box->addItem(text, int(value));
    box->setCurrentIndex(box->findData(int(m_look.*choice)));
    connect(box, &QComboBox::currentIndexChanged, this, [=, this] {
        m_look.*choice = Choice(box->currentData().toInt());
        showLook();
    });
    QLabel *label = makeName(title);
    label->setBuddy(box);
    m_form->addRow(label, box);
    return box;
}

void SessionLayoutDialog::addPills()
{
    using Field = SessionLook::Field;
    struct Value {
        QString text;
        QString name;
        Field field;
    };
    const Value values[] = {{tr("Name"), u"Name"_s, Field::Name},
                            {tr("Icon"), u"Icon"_s, Field::Icon},
                            {tr("Hidden"), u"Hidden"_s, Field::Hidden}};
    struct Pill {
        QString text;
        QString name;
        Field SessionLook::*choice;
    };
    const Pill pills[] = {{tr("Project"), u"project"_s, &SessionLook::project},
                          {tr("Account"), u"account"_s, &SessionLook::account},
                          {tr("Agent"), u"agent"_s, &SessionLook::agent},
                          {tr("Machine"), u"machine"_s, &SessionLook::machine}};

    auto *grid = new QWidget(m_page);
    grid->setObjectName(u"pills"_s);
    auto *cells = new QGridLayout(grid);
    cells->setContentsMargins(0, 0, 0, 0);
    cells->setHorizontalSpacing(10);
    cells->setVerticalSpacing(6);
    int column = 1;
    for (const Value &value : values) {
        auto *heading = new QLabel(value.text, grid);
        heading->setForegroundRole(QPalette::PlaceholderText);
        cells->addWidget(heading, 0, column, Qt::AlignHCenter);
        cells->setColumnStretch(column++, 1);
    }
    int row = 1;
    for (const Pill &pill : pills) {
        QLabel *name = makeName(pill.text);
        name->setToolTip(pill.choice == &SessionLook::account
                             ? tr("Left out when the list is grouped by it, and while there is "
                                  "only one account.")
                             : tr("Left out when the list is grouped by it."));
        cells->addWidget(name, row, 0);
        auto *buttons = new QButtonGroup(grid);
        column = 1;
        for (const Value &value : values) {
            auto *button = new QRadioButton(grid);
            button->setObjectName(pill.name + value.name);
            button->setAccessibleName(tr("%1: %2").arg(pill.text, value.text));
            button->setToolTip(value.text);
            button->setChecked(m_look.*pill.choice == value.field);
            buttons->addButton(button, int(value.field));
            cells->addWidget(button, row, column++, Qt::AlignHCenter);
        }
        connect(buttons, &QButtonGroup::idToggled, this,
                [this, choice = pill.choice](int field, bool isOn) {
                    if (!isOn)
                        return;
                    m_look.*choice = Field(field);
                    showLook();
                });
        ++row;
    }
    m_form->addRow(grid);
}

// The wheel changes a field only when the user is in it: on Windows and Linux it would else change
// whatever is under the mouse.
bool SessionLayoutDialog::eventFilter(QObject *watched, QEvent *event)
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

void SessionLayoutDialog::showLook()
{
    m_preview->setLook(m_look);
    for (mirante::SwitchBox *box : {m_withoutText, m_wideBars})
        box->setEnabled(m_look.hasProgressLine());
}

} // namespace highraven
