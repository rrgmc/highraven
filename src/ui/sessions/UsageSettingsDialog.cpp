#include "ui/sessions/UsageSettingsDialog.h"

#include "ui/panels/PanelLookForm.h"
#include "ui/sessions/FilterForm.h"
#include "ui/sessions/ValueChip.h"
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

UsageSettingsDialog::UsageSettingsDialog(const CollectorData &collector,
                                         const UsageSettings &settings, QWidget *parent,
                                         const std::optional<PanelLook> &look)
    : QDialog(parent), m_settings(settings)
{
    setObjectName(u"usageSettingsDialog"_s);
    setWindowTitle(tr("Edit panel"));

    auto *scroll = new QScrollArea(this);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *content = new QWidget;
    auto *column = new QVBoxLayout(content);
    column->setContentsMargins(16, 14, 16, 16);
    column->setSpacing(8);
    if (look) {
        m_look = new PanelLookForm(*look, content);
        column->addWidget(m_look);
    }

    auto *form = new CardForm(content);
    m_order = new QComboBox(content);
    m_order->setObjectName(u"order"_s);
    m_order->setAttribute(Qt::WA_LayoutUsesWidgetRect);
    m_order->addItem(tr("Fullest limit first"), int(UsageOrder::Fullest));
    m_order->addItem(tr("Name"), int(UsageOrder::Name));
    m_order->setCurrentIndex(m_order->findData(int(settings.order)));
    m_order->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    form->addRow(tr("Sort by"), m_order);
    const auto addSwitch = [form](const QString &text, const QString &name, bool isOn) {
        auto *box = new SwitchBox(text, form);
        box->setObjectName(name);
        box->setChecked(isOn);
        form->addRow(box);
        return box;
    };
    m_modelLimits =
        addSwitch(tr("Show the limits of single models"), u"modelLimits"_s, settings.modelLimits);
    m_modelLimits->setToolTip(tr("An account that has only such limits shows them either way."));
    m_ignoresDashboard = addSwitch(tr("Ignore the dashboard's filter"), u"ignoresDashboard"_s,
                                   !settings.usesDashboardFilter);
    m_ignoresDashboard->setToolTip(
        tr("Only the accounts and the agents of that filter count here."));
    column->addWidget(form);

    auto *hint = new QLabel(tr("Click a value to show only its accounts. Click it again to leave "
                               "them out."),
                            content);
    hint->setWordWrap(true);
    hint->setForegroundRole(QPalette::PlaceholderText);
    column->addWidget(hint);
    const auto addFilter = [&](const QString &heading, SessionFilter::Field SessionFilter::*field) {
        auto *title = Card::makeHeading(heading, content);
        auto *filter = new FilterForm(collector, settings.filter, field, content);
        column->addWidget(title);
        column->addWidget(filter);
        // With one agent there is nothing to choose.
        const bool isUsed = !filter->findChildren<ValueChip *>().isEmpty();
        title->setVisible(isUsed);
        filter->setVisible(isUsed);
        return filter;
    };
    m_accounts = addFilter(tr("Account"), &SessionFilter::account);
    m_agents = addFilter(tr("Agent"), &SessionFilter::agent);
    column->addStretch(1);
    scroll->setWidget(content);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    QPushButton *clear = buttons->addButton(tr("Clear Filter"), QDialogButtonBox::ResetRole);
    clear->setObjectName(u"clearFilter"_s);
    const auto check = [this, clear] {
        clear->setEnabled(!m_accounts->isEmpty() || !m_agents->isEmpty());
    };
    check();
    for (FilterForm *filter : {m_accounts, m_agents}) {
        connect(filter, &FilterForm::changed, this, check);
        connect(clear, &QPushButton::clicked, filter, &FilterForm::clear);
    }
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

    // As high as all of it needs, where the screen has the room.
    constexpr int width = 560;
    const int height = layout->totalSizeHint().height() - scroll->sizeHint().height() +
                       content->layout()->totalHeightForWidth(width);
    resize(width, std::min(height, screen()->availableGeometry().height() * 4 / 5));
}

UsageSettings UsageSettingsDialog::settings() const
{
    UsageSettings settings = m_settings;
    m_accounts->writeTo(settings.filter);
    m_agents->writeTo(settings.filter);
    settings.order = UsageOrder(m_order->currentData().toInt());
    settings.modelLimits = m_modelLimits->isChecked();
    settings.usesDashboardFilter = !m_ignoresDashboard->isChecked();
    return settings;
}

std::optional<PanelLook> UsageSettingsDialog::look() const
{
    return m_look ? std::optional(m_look->look()) : std::nullopt;
}

} // namespace highraven
