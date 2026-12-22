#include "ui/dashboard/DashboardFilterDialog.h"

#include "ui/dashboard/DashboardStore.h"
#include "ui/data/PanelSettings.h"
#include "ui/sessions/FilterForm.h"
#include "ui/style/Card.h"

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

DashboardFilterDialog::DashboardFilterDialog(const CollectorData &collector,
                                             const SessionFilter &filter, QWidget *parent)
    : QDialog(parent)
{
    setObjectName(u"dashboardFilterDialog"_s);
    setWindowTitle(tr("Dashboard filter"));

    // There can be many projects.
    auto *scroll = new QScrollArea(this);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *content = new QWidget;
    auto *column = new QVBoxLayout(content);
    column->setContentsMargins(16, 14, 16, 16);
    column->setSpacing(8);
    auto *hint = new QLabel(tr("Every panel of this dashboard shows only these sessions, on top of "
                               "its own filter. A panel can do without it: see its filter.\n"
                               "Click a value to show only its sessions. Click it again to leave "
                               "them out."),
                            content);
    hint->setWordWrap(true);
    hint->setForegroundRole(QPalette::PlaceholderText);
    column->addWidget(hint);
    m_form = new FilterForm(collector, filter, content);
    column->addWidget(m_form);
    column->addStretch(1);
    scroll->setWidget(content);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    QPushButton *clear = buttons->addButton(tr("Clear Filter"), QDialogButtonBox::ResetRole);
    clear->setObjectName(u"clearFilter"_s);
    const auto check = [this, clear] { clear->setEnabled(!this->filter().isEmpty()); };
    check();
    connect(m_form, &FilterForm::changed, this, check);
    connect(clear, &QPushButton::clicked, m_form, &FilterForm::clear);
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
    constexpr int width = 600;
    const int height = layout->totalSizeHint().height() - scroll->sizeHint().height() +
                       content->layout()->totalHeightForWidth(width);
    resize(width, std::min(height, screen()->availableGeometry().height() * 4 / 5));
}

SessionFilter DashboardFilterDialog::filter() const
{
    return m_form->filter();
}

void DashboardFilterDialog::edit(DashboardStore &store, const QString &dashboard,
                                 const CollectorData &collector, QWidget *parent)
{
    const Dashboard *found = store.find(dashboard);
    if (!found)
        return;
    const QJsonObject stored = found->filter; // the dashboard can go meanwhile
    DashboardFilterDialog dialog(collector, SessionFilter::fromJson(stored), parent);
    if (dialog.exec() == QDialog::Accepted)
        store.setFilter(dashboard, filterToJson(dialog.filter(), stored));
}

} // namespace highraven
