#include "ui/sessions/PanelSettingsDialog.h"

#include "ui/sessions/FilterForm.h"
#include "ui/sessions/GroupEditor.h"
#include "ui/style/NoteBar.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

SessionListSettings onlyFilter(const SessionFilter &filter)
{
    SessionListSettings settings;
    settings.filter = filter;
    return settings;
}

} // namespace

PanelSettingsDialog::PanelSettingsDialog(const CollectorData &collector,
                                         const SessionFilter &filter, const SessionFilter &saved,
                                         QWidget *parent)
    : QDialog(parent), m_collector(collector), m_isList(false), m_saved(onlyFilter(saved))
{
    build();
    showSettings(onlyFilter(filter));
}

PanelSettingsDialog::PanelSettingsDialog(const CollectorData &collector,
                                         const SessionListSettings &settings,
                                         const SessionListSettings &saved, QWidget *parent)
    : QDialog(parent), m_collector(collector), m_isList(true), m_saved(saved)
{
    build();
    showSettings(settings);
}

// Makes the form again: what is saved can have values that no session has any more.
void PanelSettingsDialog::showSettings(const SessionListSettings &settings)
{
    m_settings = settings;
    auto *content = new QWidget;
    auto *column = new QVBoxLayout(content);
    auto *hint = new QLabel(tr("Click a value to show only its sessions, and again to leave them "
                               "out."),
                            content);
    hint->setWordWrap(true);
    hint->setForegroundRole(QPalette::PlaceholderText);
    column->addWidget(hint);
    m_filter = new FilterForm(m_collector, m_settings.filter, content);
    connect(m_filter, &FilterForm::changed, this, &PanelSettingsDialog::updateSaved);
    column->addWidget(m_filter);

    if (m_isList) {
        auto *line = new QFrame(content);
        line->setFrameShape(QFrame::HLine);
        line->setForegroundRole(QPalette::Mid);
        column->addWidget(line);
        auto *form = new QFormLayout;
        form->setVerticalSpacing(10);
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        form->setRowWrapPolicy(QFormLayout::WrapLongRows);
        m_group = new GroupEditor(m_settings.group, content);
        connect(m_group, &GroupEditor::changed, this, &PanelSettingsDialog::updateSaved);
        form->addRow(tr("Group by:"), m_group);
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
        form->addRow(tr("Order:"), m_order);
        auto *shown = new QVBoxLayout; // one field, so that the boxes are evenly spaced
        shown->setSpacing(8);
        const auto add = [&](const QString &text, const QString &name, bool isOn) {
            auto *box = new QCheckBox(text, content);
            box->setObjectName(name);
            box->setChecked(isOn);
            box->setAttribute(Qt::WA_LayoutUsesWidgetRect);
            connect(box, &QCheckBox::toggled, this, &PanelSettingsDialog::updateSaved);
            shown->addWidget(box);
            return box;
        };
        m_summaries = add(tr("Summaries"), u"summaries"_s, m_settings.summaries);
        m_ended = add(tr("Ended sessions"), u"ended"_s, m_settings.ended);
        m_archived = add(tr("Archived sessions"), u"archived"_s, m_settings.archived);
        form->addRow(tr("Show:"), shown);
        column->addLayout(form);
    }
    column->addStretch(1);
    m_scroll->setWidget(content); // deletes the one before
    updateSaved();
}

// What is around the form.
void PanelSettingsDialog::build()
{
    setObjectName(u"panelSettingsDialog"_s);
    setWindowTitle(m_isList ? tr("Filter and groups") : tr("Filter"));

    // There can be many projects.
    m_scroll = new QScrollArea(this);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_scroll->setWidgetResizable(true);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    // Under the form: above it, it would move the values away from the mouse when it comes.
    m_unsaved = new QWidget(this);
    m_unsaved->setObjectName(u"notSaved"_s);
    auto *unsaved = new QHBoxLayout(m_unsaved);
    unsaved->setContentsMargins(12, 4, 12, 4);
    auto *warning = new NoteBar(8, m_unsaved);
    warning->setText(tr("Not saved. OK keeps this until High Raven closes, Save for good."));
    warning->show();
    unsaved->addWidget(warning, 1);
    auto *revert = new QPushButton(tr("Revert to Saved"), m_unsaved);
    revert->setObjectName(u"revertToSaved"_s);
    revert->setAutoDefault(false);
    connect(revert, &QPushButton::clicked, this, [this] { showSettings(m_saved); });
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
    layout->addWidget(m_scroll, 1);
    layout->addWidget(m_unsaved);
    auto *foot = new QHBoxLayout;
    foot->setContentsMargins(12, 4, 12, 12);
    foot->addWidget(buttons);
    layout->addLayout(foot);
    resize(560, m_isList ? 600 : 460);
}

void PanelSettingsDialog::updateSaved()
{
    m_clear->setEnabled(!filter().isEmpty());
    const bool isSaved = isSame(settings(), m_saved);
    m_save->setEnabled(!isSaved);
    m_unsaved->setVisible(!isSaved);
}

SessionFilter PanelSettingsDialog::filter() const
{
    return m_filter->filter();
}

SessionListSettings PanelSettingsDialog::settings() const
{
    SessionListSettings settings = m_settings;
    settings.filter = filter();
    if (m_group) {
        settings.group = m_group->group();
        settings.order = SessionOrder(m_order->currentData().toInt());
        settings.summaries = m_summaries->isChecked();
        settings.ended = m_ended->isChecked();
        settings.archived = m_archived->isChecked();
    }
    return settings;
}

} // namespace highraven
