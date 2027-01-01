#include "ui/sessions/PlainSettingsDialog.h"

#include "mirante/dashboard/panels/PanelLookForm.h"
#include "mirante/look/Card.h"
#include "mirante/look/SwitchBox.h"
#include "ui/sessions/FilterForm.h"
#include "ui/sessions/ValueChip.h"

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

PlainSettingsDialog::PlainSettingsDialog(const CollectorData &collector,
                                         const SessionFilter &filter, bool usesDashboardFilter,
                                         QWidget *parent,
                                         const std::optional<mirante::PanelLook> &look,
                                         const FilterAround &around, const QString &hint,
                                         const QString &aboutDashboard)
    : QDialog(parent),
      m_collector(collector),
      m_filter(filter),
      m_around(new FilterAroundParts(around, usesDashboardFilter, hint, aboutDashboard, this))
{
    setWindowTitle(tr("Edit panel"));
    m_content = new QWidget(this);
    m_column = new QVBoxLayout(m_content);
    m_column->setContentsMargins(16, 14, 16, 16);
    m_column->setSpacing(8);
    if (look) {
        m_look = new mirante::PanelLookForm(*look, m_content);
        m_around->addChoice(m_look);
        m_column->addWidget(m_look);
    }
    m_form = new mirante::CardForm(m_content);
    m_column->addWidget(m_form);
}

QCheckBox *PlainSettingsDialog::addSwitch(const QString &text, const QString &name, bool isOn)
{
    auto *box = new mirante::SwitchBox(text, m_form);
    box->setObjectName(name);
    box->setChecked(isOn);
    m_form->addRow(box);
    return box;
}

void PlainSettingsDialog::addHint()
{
    m_around->addTexts(m_column);
}

void PlainSettingsDialog::addFilter(const QString &heading,
                                    SessionFilter::Field SessionFilter::*field)
{
    auto *title = mirante::Card::makeHeading(heading, m_content);
    auto *filter = new FilterForm(m_collector, m_filter, field, m_content);
    m_column->addWidget(title);
    m_column->addWidget(filter);
    // There can be nothing to choose, as with one agent.
    const bool isUsed = !filter->findChildren<ValueChip *>().isEmpty();
    title->setVisible(isUsed);
    filter->setVisible(isUsed);
    m_filters.push_back(filter);
    m_around->addOwn(filter);
}

void PlainSettingsDialog::finish()
{
    m_column->addStretch(1);
    auto *scroll = new QScrollArea(this);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidget(m_content);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    QPushButton *clear = buttons->addButton(tr("Clear Filter"), QDialogButtonBox::ResetRole);
    clear->setObjectName(u"clearFilter"_s);
    const auto check = [this, clear] {
        clear->setEnabled(m_around->isOwn() &&
                          std::ranges::any_of(m_filters, [](const FilterForm *filter) {
                              return !filter->isEmpty();
                          }));
    };
    check();
    connect(m_around, &FilterAroundParts::changed, this, check);
    for (FilterForm *filter : m_filters) {
        connect(filter, &FilterForm::changed, this, check);
        connect(clear, &QPushButton::clicked, filter, &FilterForm::clear);
    }
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(scroll, 1);
    layout->addWidget(new mirante::Hairline(this));
    auto *foot = new QHBoxLayout;
    foot->setContentsMargins(16, 12, 16, 12);
    foot->addWidget(buttons);
    layout->addLayout(foot);

    // As high as all of it needs, where the screen has the room.
    constexpr int width = 560;
    const int height = layout->totalSizeHint().height() - scroll->sizeHint().height() +
                       m_column->totalHeightForWidth(width);
    resize(width, std::min(height, screen()->availableGeometry().height() * 4 / 5));
}

void PlainSettingsDialog::writeTo(SessionFilter &filter) const
{
    for (const FilterForm *form : m_filters)
        form->writeTo(filter);
}

std::optional<mirante::PanelLook> PlainSettingsDialog::look() const
{
    return m_look ? std::optional(m_look->look()) : std::nullopt;
}

} // namespace highraven
