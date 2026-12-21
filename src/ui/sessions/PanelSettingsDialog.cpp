#include "ui/sessions/PanelSettingsDialog.h"

#include "ui/rows/RowDrawing.h"
#include "ui/sessions/FilterForm.h"
#include "ui/sessions/GroupEditor.h"
#include "ui/style/Card.h"
#include "ui/style/SwitchBox.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QLabel>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QVBoxLayout>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

PanelSettingsDialog::PanelSettingsDialog(const CollectorData &collector,
                                         const FilterSettings &settings,
                                         const FilterSettings &saved,
                                         const QList<GroupLevel> &columns, QWidget *parent)
    : QDialog(parent),
      m_collector(collector),
      m_isList(false),
      m_filterSettings(settings),
      m_savedFilter(saved),
      m_offered(columns)
{
    build();
    showSettings();
    fit();
}

PanelSettingsDialog::PanelSettingsDialog(const CollectorData &collector,
                                         const SessionListSettings &settings,
                                         const SessionListSettings &saved, QWidget *parent)
    : QDialog(parent), m_collector(collector), m_isList(true), m_settings(settings), m_saved(saved)
{
    build();
    showSettings();
    fit();
}

void PanelSettingsDialog::goBack()
{
    m_settings = m_saved;
    m_filterSettings = m_savedFilter;
    showSettings();
}

QCheckBox *PanelSettingsDialog::addSwitch(CardForm *form, const QString &text, const QString &name,
                                          bool isOn)
{
    auto *box = new SwitchBox(text, form);
    box->setObjectName(name);
    box->setChecked(isOn);
    connect(box, &QCheckBox::toggled, this, &PanelSettingsDialog::updateSaved);
    form->addRow(box);
    return box;
}

// Makes the form again: what is saved can have values that no session has any more.
void PanelSettingsDialog::showSettings()
{
    auto *content = new QWidget;
    auto *column = new QVBoxLayout(content);
    column->setContentsMargins(16, 14, 16, 16);
    column->setSpacing(6);
    column->addWidget(Card::makeHeading(tr("Filter"), content));
    auto *hint = new QLabel(tr("Click a value to show only its sessions. Click it again to leave "
                               "them out."),
                            content);
    hint->setWordWrap(true);
    hint->setForegroundRole(QPalette::PlaceholderText);
    column->addWidget(hint);
    m_filter = new FilterForm(m_collector, m_isList ? m_settings.filter : m_filterSettings.filter,
                              content);
    connect(m_filter, &FilterForm::changed, this, &PanelSettingsDialog::updateSaved);
    column->addSpacing(2);
    column->addWidget(m_filter);

    column->addSpacing(14);
    column->addWidget(Card::makeHeading(tr("View"), content));
    auto *form = new CardForm(content);
    if (m_isList) {
        m_group = new GroupEditor(m_settings.group, content);
        connect(m_group, &GroupEditor::changed, this, &PanelSettingsDialog::updateSaved);
        form->addRow(tr("Group by"), m_group);
        m_order = new QComboBox(content);
        m_order->setObjectName(u"order"_s);
        m_order->setAttribute(Qt::WA_LayoutUsesWidgetRect); // in line with the groups
        for (const SessionOrder order : kSessionOrders) {
            m_order->addItem(nameOf(order), int(order));
            if (order == m_settings.order)
                m_order->setCurrentIndex(m_order->count() - 1);
        }
        m_order->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        connect(m_order, &QComboBox::currentIndexChanged, this, &PanelSettingsDialog::updateSaved);
        form->addRow(tr("Sort by"), m_order);
        m_tasks =
            addSwitch(form, tr("Show the step a session works on"), u"tasks"_s, m_settings.tasks);
        m_summaries = addSwitch(form, tr("Show summaries"), u"summaries"_s, m_settings.summaries);
        m_repositories = addSwitch(form, tr("Show repositories and branches"), u"repositories"_s,
                                   m_settings.repositories);
        m_ended = addSwitch(form, tr("Show ended sessions"), u"ended"_s, m_settings.ended);
        m_archived =
            addSwitch(form, tr("Show archived sessions"), u"archived"_s, m_settings.archived);
    } else {
        m_columns.clear();
        for (const GroupLevel level : m_offered) {
            m_columns.append(
                {level,
                 addSwitch(form,
                           level == GroupLevel::Account ? tr("Show the account")
                                                        : tr("Show the machine"),
                           toText(level) + "Column"_L1, m_filterSettings.columns.contains(level))});
        }
    }
    column->addWidget(form);
    column->addStretch(1);
    m_scroll->setWidget(content); // deletes the one before
    updateSaved();
}

// What is around the form.
void PanelSettingsDialog::build()
{
    setObjectName(u"panelSettingsDialog"_s);
    setWindowTitle(m_isList ? tr("Filter and groups") : tr("Filter and view"));

    // There can be many projects.
    m_scroll = new QScrollArea(this);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setWidgetResizable(true);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    // Under the form: above it, it would move the values away from the mouse when it comes.
    m_unsaved = new QWidget(this);
    m_unsaved->setObjectName(u"notSaved"_s);
    auto *around = new QVBoxLayout(m_unsaved);
    around->setContentsMargins(16, 12, 16, 0);
    auto *card = new Card(m_unsaved);
    card->setTint(rowcolours::attention);
    around->addWidget(card);
    auto *unsaved = new QHBoxLayout(card);
    unsaved->setContentsMargins(14, 8, 8, 8);
    unsaved->setSpacing(12);
    auto *warning =
        new QLabel(tr("Not saved. OK keeps this until High Raven closes, Save for good."), card);
    warning->setWordWrap(true);
    unsaved->addWidget(warning, 1);
    auto *revert = new QPushButton(tr("Revert to Saved"), card);
    revert->setObjectName(u"revertToSaved"_s);
    revert->setAutoDefault(false);
    connect(revert, &QPushButton::clicked, this, [this] { goBack(); });
    unsaved->addWidget(revert);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_clear = buttons->addButton(tr("Clear Filter"), QDialogButtonBox::ResetRole);
    m_clear->setObjectName(u"clearFilter"_s);
    connect(m_clear, &QPushButton::clicked, this, [this] { m_filter->clear(); });
    m_save = buttons->addButton(tr("Save"), QDialogButtonBox::ActionRole);
    m_save->setObjectName(u"save"_s);
    connect(m_save, &QPushButton::clicked, this, [this] {
        m_isToSave = true;
        accept();
    });
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(m_scroll, 1);
    layout->addWidget(new Hairline(this));
    layout->addWidget(m_unsaved);
    auto *foot = new QHBoxLayout;
    foot->setContentsMargins(16, 12, 16, 12);
    foot->addWidget(buttons);
    layout->addLayout(foot);
}

// Makes the window as high as all of it needs, where the screen has the room.
void PanelSettingsDialog::fit()
{
    constexpr int width = 600;
    // Only with the notice is there a text that wraps in it. Without one there is no such height.
    const int all = layout()->hasHeightForWidth() ? layout()->totalHeightForWidth(width)
                                                  : layout()->totalSizeHint().height();
    const int height = all - m_scroll->sizeHint().height() +
                       m_scroll->widget()->layout()->totalHeightForWidth(width);
    resize(width, std::min(height, screen()->availableGeometry().height() * 4 / 5));
}

void PanelSettingsDialog::updateSaved()
{
    m_clear->setEnabled(!filter().isEmpty());
    const bool isSaved =
        m_isList ? isSame(settings(), m_saved) : isSame(filterSettings(), m_savedFilter);
    m_save->setEnabled(!isSaved);
    m_unsaved->setVisible(!isSaved);
}

SessionFilter PanelSettingsDialog::filter() const
{
    return m_filter->filter();
}

FilterSettings PanelSettingsDialog::filterSettings() const
{
    FilterSettings settings = m_filterSettings;
    settings.filter = filter();
    settings.columns.clear();
    for (const auto &[level, box] : m_columns) {
        if (box->isChecked())
            settings.columns.append(level);
    }
    return settings;
}

SessionListSettings PanelSettingsDialog::settings() const
{
    SessionListSettings settings = m_settings;
    settings.filter = filter();
    if (m_group) {
        settings.group = m_group->group();
        settings.order = SessionOrder(m_order->currentData().toInt());
        settings.tasks = m_tasks->isChecked();
        settings.summaries = m_summaries->isChecked();
        settings.repositories = m_repositories->isChecked();
        settings.ended = m_ended->isChecked();
        settings.archived = m_archived->isChecked();
    }
    return settings;
}

} // namespace highraven
