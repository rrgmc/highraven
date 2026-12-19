#include "ui/sessions/PanelSettingsDialog.h"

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
    column->setContentsMargins(16, 14, 16, 16);
    column->setSpacing(6);
    column->addWidget(Card::makeHeading(tr("Filter"), content));
    auto *hint = new QLabel(tr("Click a value to show only its sessions. Click it again to leave "
                               "them out."),
                            content);
    hint->setWordWrap(true);
    hint->setForegroundRole(QPalette::PlaceholderText);
    column->addWidget(hint);
    m_filter = new FilterForm(collector, filter, content);
    column->addSpacing(2);
    column->addWidget(m_filter);

    if (isList) {
        column->addSpacing(14);
        column->addWidget(Card::makeHeading(tr("View"), content));
        auto *form = new CardForm(content);
        m_group = new GroupEditor(m_settings.group, content);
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
        form->addRow(tr("Sort by"), m_order);
        const auto add = [&](const QString &text, const QString &name, bool isOn) {
            auto *box = new SwitchBox(text, content);
            box->setObjectName(name);
            box->setChecked(isOn);
            form->addRow(box);
            return box;
        };
        m_summaries = add(tr("Show summaries"), u"summaries"_s, m_settings.summaries);
        m_ended = add(tr("Show ended sessions"), u"ended"_s, m_settings.ended);
        m_archived = add(tr("Show archived sessions"), u"archived"_s, m_settings.archived);
        column->addWidget(form);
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
    layout->setSpacing(0);
    layout->addWidget(scroll, 1);
    layout->addWidget(new Hairline(this));
    auto *foot = new QHBoxLayout;
    foot->setContentsMargins(16, 12, 16, 12);
    foot->addWidget(buttons);
    layout->addLayout(foot);
    // All of it, where the screen has the room.
    constexpr int width = 600;
    const int height =
        content->layout()->totalHeightForWidth(width) + buttons->sizeHint().height() + 25;
    resize(width, std::min(height, screen()->availableGeometry().height() * 4 / 5));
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
