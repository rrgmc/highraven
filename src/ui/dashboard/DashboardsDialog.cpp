// Copied from src/ui/RootDashboardsDialog.cpp of mirante-core
// (https://github.com/rrgmc/mirante-core), and adapted.
// Copyright (c) 2026 Rangel Reale, MIT license: licenses/mirante-core.txt
#include "ui/dashboard/DashboardsDialog.h"

#include "mirante/dashboard/DashboardDialog.h"
#include "mirante/dashboard/DashboardStore.h"
#include "ui/dashboard/DashboardFiles.h"
#include "ui/style/Icons.h"

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>

namespace highraven
{

DashboardsDialog::DashboardsDialog(mirante::DashboardStore &store, SessionLayouts *layouts,
                                   std::function<bool(const QString &)> isOpen, QWidget *parent)
    : QDialog(parent),
      m_store(store),
      m_layouts(layouts),
      m_isOpen(std::move(isOpen)),
      m_list(new QListWidget(this))
{
    setObjectName(QStringLiteral("dashboardsDialog"));
    setWindowTitle(tr("All dashboards"));
    resize(460, 380);
    m_confirm = [this](const QString &name) {
        QMessageBox box(QMessageBox::Warning, tr("Delete dashboard"),
                        tr("Delete the dashboard \"%1\", with its panels and their settings? This "
                           "cannot be undone.")
                            .arg(name),
                        QMessageBox::Cancel, this);
        box.setTextFormat(Qt::PlainText);
        box.setObjectName(QStringLiteral("confirmDelete"));
        const QPushButton *yes = box.addButton(tr("Delete"), QMessageBox::DestructiveRole);
        box.setDefaultButton(QMessageBox::Cancel);
        box.exec();
        return box.clickedButton() == static_cast<const QAbstractButton *>(yes);
    };

    m_list->setObjectName(QStringLiteral("dashboardList"));
    auto *side = new QVBoxLayout;
    const auto add = [&](const QString &text, const QString &name, bool forOne, auto command) {
        auto *button = new QPushButton(text, this);
        button->setObjectName(name);
        button->setAutoDefault(false);
        connect(button, &QPushButton::clicked, this, command);
        side->addWidget(button);
        if (forOne)
            m_forOne << button;
        return button;
    };
    const auto open = [this] {
        if (const QString id = selected(); !id.isEmpty())
            emit openRequested(id);
    };
    add(tr("Open"), QStringLiteral("openButton"), true, open)->setDefault(true);
    add(tr("Edit..."), QStringLiteral("editButton"), true,
        [this] { mirante::DashboardDialog::edit(m_store, selected(), this); });
    add(tr("Duplicate"), QStringLiteral("duplicateButton"), true, [this] {
        if (const QString id = m_store.duplicate(selected()); !id.isEmpty())
            emit openRequested(id);
    });
    add(tr("Export..."), QStringLiteral("exportButton"), true,
        [this] { dashboardfiles::exportTo(m_store, m_layouts, selected(), this); });
    add(tr("Delete..."), QStringLiteral("deleteButton"), true, [this] { deleteSelected(); });
    side->addStretch(1);
    add(tr("Import..."), QStringLiteral("importButton"), false, [this] {
        const QString id = dashboardfiles::importFrom(m_store, m_layouts, this);
        if (!id.isEmpty())
            emit openRequested(id);
    });

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    auto *row = new QHBoxLayout;
    row->addWidget(m_list, 1);
    row->addLayout(side);
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(row, 1);
    layout->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_list, &QListWidget::itemActivated, this, open);
    connect(m_list, &QListWidget::currentItemChanged, this, [this] {
        for (QPushButton *button : std::as_const(m_forOne))
            button->setEnabled(m_list->currentItem());
    });
    for (const auto change : {&mirante::DashboardStore::added, &mirante::DashboardStore::removed,
                              &mirante::DashboardStore::detailsChanged})
        connect(&store, change, this, &DashboardsDialog::refresh);
    connect(&store, &mirante::DashboardStore::orderChanged, this, &DashboardsDialog::refresh);
    refresh();
    if (!m_list->currentItem())
        m_list->setCurrentRow(0);
}

void DashboardsDialog::setConfirm(std::function<bool(const QString &name)> confirm)
{
    m_confirm = std::move(confirm);
}

QString DashboardsDialog::selected() const
{
    const QListWidgetItem *item = m_list->currentItem();
    return item ? item->data(Qt::UserRole).toString() : QString();
}

void DashboardsDialog::refresh()
{
    const QString id = selected();
    const int row = m_list->currentRow();
    m_list->clear();
    for (const mirante::Dashboard &dashboard : m_store.dashboards()) {
        auto *item = new QListWidgetItem(
            m_isOpen(dashboard.id) ? dashboard.name : tr("%1 (closed)").arg(dashboard.name),
            m_list);
        item->setData(Qt::UserRole, dashboard.id);
        item->setIcon(mirante::icons::colorDot(QColor(dashboard.color)));
        if (dashboard.id == id)
            m_list->setCurrentItem(item);
    }
    // After a deletion, the next one.
    if (!m_list->currentItem())
        m_list->setCurrentRow(qMin(row, m_list->count() - 1));
    for (QPushButton *button : std::as_const(m_forOne))
        button->setEnabled(m_list->currentItem());
}

void DashboardsDialog::deleteSelected()
{
    const mirante::Dashboard *dashboard = m_store.find(selected());
    if (!dashboard)
        return;
    const QString id = dashboard->id;
    if (m_confirm(dashboard->name))
        m_store.remove(id);
}

} // namespace highraven
