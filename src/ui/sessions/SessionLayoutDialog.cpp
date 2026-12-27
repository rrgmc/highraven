#include "ui/sessions/SessionLayoutDialog.h"

#include "dialogs/AppStyle.h"
#include "dialogs/DialogParts.h"
#include "dialogs/TabList.h"
#include "ui/data/SessionLayouts.h"
#include "ui/sessions/LayoutPreview.h"
#include "ui/style/Card.h"
#include "ui/style/SwitchBox.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QEvent>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScreen>
#include <QSpinBox>
#include <QTabWidget>
#include <QVBoxLayout>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kNameWidth = 280;
constexpr QSize kSize{860, 700}; // where the screen has the room

} // namespace

SessionLayoutDialog::SessionLayoutDialog(const SessionLayout &layout, const PillLooks &looks,
                                         int panels, QWidget *parent)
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

    m_preview = new LayoutPreview(looks, this);
    auto *all = new QVBoxLayout(this);
    all->setSpacing(10);
    all->addLayout(head);
    all->addWidget(makeChoices());
    all->addWidget(m_preview, 1);
    all->addWidget(buttons);

    showLook();
    if (m_name->isEnabled()) {
        m_name->selectAll();
        m_name->setFocus();
    }
    const QSize room = screen()->availableGeometry().size();
    resize(kSize.boundedTo({room.width() * 95 / 100, room.height() * 9 / 10}));
}

QString SessionLayoutDialog::layoutName() const
{
    return m_name->text().simplified();
}

QTabWidget *SessionLayoutDialog::makeChoices()
{
    auto *pages = new QTabWidget(this);
    pages->setObjectName(u"layoutChoices"_s);
    AppStyle::setFormTabs(pages, 0);
    TabList::addTo(pages);
    const auto addPage = [this, pages](const QString &text) {
        m_page = new QWidget(pages);
        auto *groups = new QHBoxLayout(m_page);
        groups->setContentsMargins(0, 8, 0, 0);
        groups->setSpacing(12);
        pages->addTab(m_page, text);
    };

    addPage(tr("Title and rows"));
    addGroup(tr("State and title"));
    addBox<SessionLook::Mark>(tr("Agent state"), u"stateLook"_s, &SessionLook::state,
                              {{tr("Label"), SessionLook::Mark::Label},
                               {tr("Colored circle"), SessionLook::Mark::Symbol},
                               {tr("Hidden"), SessionLook::Mark::Hidden}});
    addBox<SessionLook::Mark>(tr("Work status"), u"statusLook"_s, &SessionLook::status,
                              {{tr("Label"), SessionLook::Mark::Label},
                               {tr("Colored square"), SessionLook::Mark::Symbol},
                               {tr("Hidden"), SessionLook::Mark::Hidden}});
    QComboBox *place =
        addBox<SessionLook::Title>(tr("Title"), u"titlePlace"_s, &SessionLook::title,
                                   {{tr("Beside the status"), SessionLook::Title::Beside},
                                    {tr("On a line of its own"), SessionLook::Title::Below}});
    const auto hasMarks = [](const SessionLook &look) { return look.hasMarks(); };
    onlyWhen(place, hasMarks);
    onlyWhen(m_form->labelForField(place), hasMarks);
    QComboBox *statePlace = addBox<SessionLook::StatePlace>(
        tr("Place of the state"), u"statePlace"_s, &SessionLook::statePlace,
        {{tr("Before the status"), SessionLook::StatePlace::Status},
         {tr("Before the title"), SessionLook::StatePlace::Title}});
    statePlace->setToolTip(tr("For a title on a line of its own, with both the state and the "
                              "status shown."));
    const auto hasStatePlace = [](const SessionLook &look) { return look.hasStatePlace(); };
    onlyWhen(statePlace, hasStatePlace);
    onlyWhen(m_form->labelForField(statePlace), hasStatePlace);
    addGroup(tr("Rows"));
    addBox<SessionLook::Spacing>(tr("Space"), u"spacing"_s, &SessionLook::spacing,
                                 {{tr("Small"), SessionLook::Spacing::Tight},
                                  {tr("Medium"), SessionLook::Spacing::Medium},
                                  {tr("Large"), SessionLook::Spacing::Wide}});
    addSwitch(tr("Highlight the last active one"), u"highlightsLatest"_s,
              tr("The last active session of each group. A list sorted by last activity has no "
                 "need for it, and never shows it."),
              &SessionLook::highlightsLatest);
    onlyWhen(addSwitch(tr("Fade the highlight after 15 seconds"), u"highlightFades"_s,
                       tr("The highlight goes when the session was not active for 15 seconds, and "
                          "comes back with its next activity."),
                       &SessionLook::highlightFades),
             [](const SessionLook &look) { return look.highlightsLatest; });
    addSwitch(tr("Shade every other row"), u"stripes"_s, {}, &SessionLook::stripes);

    addPage(tr("Pills and numbers"));
    addGroup(tr("Pills"));
    const auto fieldsWith = [](const QString &unlessGrouped) {
        return std::vector<std::pair<QString, SessionLook::Field>>{
            {tr("Always"), SessionLook::Field::Always},
            {unlessGrouped, SessionLook::Field::UnlessGrouped},
            {tr("As an icon"), SessionLook::Field::Icon},
            {tr("Hidden"), SessionLook::Field::Hidden}};
    };
    const auto fields = fieldsWith(tr("Unless grouped by it"));
    addBox(tr("Project"), u"projectField"_s, &SessionLook::project, fields);
    addBox(tr("Account"), u"accountField"_s, &SessionLook::account,
           fieldsWith(tr("With more than one account")));
    addBox(tr("Agent"), u"agentField"_s, &SessionLook::agent, fields);
    addBox(tr("Machine"), u"machineField"_s, &SessionLook::machine, fields);
    addBox<SessionLook::Pills>(tr("Place"), u"pillsPlace"_s, &SessionLook::pills,
                               {{tr("At the right"), SessionLook::Pills::Right},
                                {tr("At the left"), SessionLook::Pills::Left}})
        ->setToolTip(tr("At the left they follow the title, or the status where the title is on a "
                        "line of its own. A narrow panel always has them at the left."));
    addGroup(tr("Numbers"));
    addBox<SessionLook::Context>(tr("Context size"), u"context"_s, &SessionLook::context,
                                 {{tr("Percentage and pie"), SessionLook::Context::Pie},
                                  {tr("Tokens and bar"), SessionLook::Context::Bar},
                                  {tr("Tokens"), SessionLook::Context::Number},
                                  {tr("Tokens, only from 80%"), SessionLook::Context::From80},
                                  {tr("Hidden"), SessionLook::Context::Hidden}});
    addSwitch(tr("Show the working time"), u"workingTime"_s, {}, &SessionLook::workingTime);
    addSwitch(tr("Show the last activity"), u"lastActivity"_s, {}, &SessionLook::lastActivity);

    addPage(tr("Work and branches"));
    addGroup(tr("Work"));
    addBox<SessionLook::Progress>(tr("Progress"), u"progress"_s, &SessionLook::progress,
                                  {{tr("A piece for each step"), SessionLook::Progress::Segments},
                                   {tr("Bar and percentage"), SessionLook::Progress::Bar},
                                   {tr("Count beside the title"), SessionLook::Progress::Count},
                                   {tr("Hidden"), SessionLook::Progress::Hidden}})
        ->setToolTip(tr("How far a session is and the step it works on, from its list of tasks or "
                        "from /highraven-progress. With more than 12 steps, or none that are "
                        "known, it is always a bar and a percentage."));
    addSwitch(tr("Show the summary"), u"summaries"_s, {}, &SessionLook::summary);
    addGroup(tr("Branches and pull requests"));
    addBranches();
    return pages;
}

void SessionLayoutDialog::addGroup(const QString &heading)
{
    auto *column = new QVBoxLayout;
    column->setSpacing(4);
    column->addWidget(Card::makeHeading(heading, m_page));
    auto *card = new Card(m_page);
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
    column->addWidget(card, 1);
    qobject_cast<QHBoxLayout *>(m_page->layout())->addLayout(column, 1);
}

QWidget *SessionLayoutDialog::addSwitch(const QString &text, const QString &name,
                                        const QString &toolTip, bool SessionLook::*choice)
{
    auto *box = new SwitchBox(text, m_page);
    box->setObjectName(name);
    box->setAttribute(Qt::WA_LayoutUsesWidgetRect); // in line with the names
    box->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    box->setToolTip(toolTip);
    box->setChecked(m_look.*choice);
    m_form->addRow(box);
    connect(box, &QCheckBox::toggled, this, [=, this](bool isOn) {
        m_look.*choice = isOn;
        showLook();
    });
    return box;
}

template <typename Choice>
QComboBox *SessionLayoutDialog::makeBox(const QString &name, Choice SessionLook::*choice,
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
    return box;
}

template <typename Choice>
QComboBox *SessionLayoutDialog::addBox(const QString &title, const QString &name,
                                       Choice SessionLook::*choice,
                                       const std::vector<std::pair<QString, Choice>> &values)
{
    QComboBox *box = makeBox(name, choice, values);
    m_form->addRow(title, box);
    return box;
}

void SessionLayoutDialog::addBranches()
{
    using Repositories = SessionLook::Repositories;
    using Pulls = SessionLook::Pulls;
    using Checks = SessionLook::Checks;
    QComboBox *repositories = makeBox<Repositories>(u"repositories"_s, &SessionLook::repositories,
                                                    {{tr("All"), Repositories::All},
                                                     {tr("At most"), Repositories::AtMost},
                                                     {tr("Hidden"), Repositories::Hidden}});
    auto *both = new QWidget(m_page);
    auto *most = new QSpinBox(both);
    most->setObjectName(u"mostRepositories"_s);
    most->setAccessibleName(tr("The most branches"));
    most->setAttribute(Qt::WA_LayoutUsesWidgetRect);
    most->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    most->setFocusPolicy(Qt::StrongFocus);
    most->installEventFilter(this);
    most->setRange(1, SessionLook::kMostRepositories);
    most->setValue(m_look.mostRepositories);
    most->setToolTip(tr("Those with a problem come first. The last line says how many more there "
                        "are."));
    connect(most, &QSpinBox::valueChanged, this, [this](int number) {
        m_look.mostRepositories = number;
        showLook();
    });
    onlyWhen(most,
             [](const SessionLook &look) { return look.repositories == Repositories::AtMost; });
    auto *row = new QHBoxLayout(both);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(6);
    row->addWidget(repositories, 1);
    row->addWidget(most);
    both->setFocusProxy(repositories);
    m_form->addRow(tr("Branches"), both);

    addBox<Pulls>(tr("Pull requests"), u"pulls"_s, &SessionLook::pulls,
                  {{tr("All"), Pulls::All},
                   {tr("Only with a problem"), Pulls::Problems},
                   {tr("Hidden"), Pulls::Hidden}})
        ->setToolTip(tr("A problem is a conflict, a request for changes, or a failed check. "
                        "Without the branches, the pull requests are beside the session's title."));
    QComboBox *checks = addBox<Checks>(tr("Checks"), u"checks"_s, &SessionLook::checks,
                                       {{tr("Always"), Checks::Always},
                                        {tr("Unless all passed"), Checks::UnlessPassed},
                                        {tr("Hidden"), Checks::Hidden}});
    const auto hasPulls = [](const SessionLook &look) { return look.pulls != Pulls::Hidden; };
    onlyWhen(checks, hasPulls);
    onlyWhen(m_form->labelForField(checks), hasPulls);
}

void SessionLayoutDialog::onlyWhen(QWidget *field,
                                   std::function<bool(const SessionLook &)> hasEffect)
{
    m_effects.push_back(
        [this, field, hasEffect = std::move(hasEffect)] { field->setEnabled(hasEffect(m_look)); });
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
    for (const auto &enable : m_effects)
        enable();
    m_preview->setLook(m_look);
}

} // namespace highraven
