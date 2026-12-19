#include "ui/sessions/PanelSettingsDialog.h"

#include "ui/sessions/FilterForm.h"
#include "ui/sessions/GroupEditor.h"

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

PanelSettingsDialog::PanelSettingsDialog(const CollectorData &collector,
                                         const SessionFilter &filter, QWidget *parent)
    : QDialog(parent)
{
    build(collector, filter, false);
}

PanelSettingsDialog::PanelSettingsDialog(const CollectorData &collector,
                                         const SessionListSettings &settings, QWidget *parent)
    : QDialog(parent), m_settings(settings)
{
    build(collector, settings.filter, true);
}

void PanelSettingsDialog::build(const CollectorData &collector, const SessionFilter &filter,
                                bool isList)
{
    setObjectName(u"panelSettingsDialog"_s);
    setWindowTitle(isList ? tr("Filter and groups") : tr("Filter"));

    auto *content = new QWidget;
    auto *column = new QVBoxLayout(content);
    auto *hint = new QLabel(tr("Click a value to show only its sessions, and again to leave them "
                               "out."),
                            content);
    hint->setWordWrap(true);
    hint->setForegroundRole(QPalette::PlaceholderText);
    column->addWidget(hint);
    m_filter = new FilterForm(collector, filter, content);
    column->addWidget(m_filter);

    if (isList) {
        auto *line = new QFrame(content);
        line->setFrameShape(QFrame::HLine);
        line->setForegroundRole(QPalette::Mid);
        column->addWidget(line);
        auto *form = new QFormLayout;
        form->setVerticalSpacing(10);
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        form->setRowWrapPolicy(QFormLayout::WrapLongRows);
        m_group = new GroupEditor(m_settings.group, content);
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
        form->addRow(tr("Order:"), m_order);
        auto *shown = new QVBoxLayout; // one field, so that the boxes are evenly spaced
        shown->setSpacing(8);
        const auto add = [&](const QString &text, const QString &name, bool isOn) {
            auto *box = new QCheckBox(text, content);
            box->setObjectName(name);
            box->setChecked(isOn);
            box->setAttribute(Qt::WA_LayoutUsesWidgetRect);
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

    // There can be many projects.
    auto *scroll = new QScrollArea(this);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidget(content);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    auto *clear = buttons->addButton(tr("Clear Filter"), QDialogButtonBox::ResetRole);
    clear->setObjectName(u"clearFilter"_s);
    const auto showClear = [this, clear] { clear->setEnabled(!m_filter->filter().isEmpty()); };
    showClear();
    connect(m_filter, &FilterForm::changed, this, showClear);
    connect(clear, &QPushButton::clicked, m_filter, &FilterForm::clear);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(scroll, 1);
    auto *foot = new QHBoxLayout;
    foot->setContentsMargins(12, 4, 12, 12);
    foot->addWidget(buttons);
    layout->addLayout(foot);
    resize(560, isList ? 600 : 460);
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
