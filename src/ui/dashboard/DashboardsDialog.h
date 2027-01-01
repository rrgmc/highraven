// Copied from src/ui/RootDashboardsDialog.h of mirante-core
// (https://github.com/rrgmc/mirante-core), and adapted. Copyright (c) 2026 Rangel Reale, MIT
// license: licenses/mirante-core.txt
#pragma once

#include <QDialog>

#include <functional>

class QListWidget;
class QPushButton;

namespace mirante
{
class DashboardStore;
} // namespace mirante

namespace highraven
{

class SessionLayouts;

// Every dashboard, also those whose tab is closed: the way to open one again, and the only place
// that deletes one.
class DashboardsDialog : public QDialog
{
    Q_OBJECT

public:
    DashboardsDialog(mirante::DashboardStore &store, SessionLayouts *layouts,
                     std::function<bool(const QString &)> isOpen, QWidget *parent = nullptr);

    void refresh(); // when a tab opened or closed

    // Asks before one is deleted. Tests replace it.
    void setConfirm(std::function<bool(const QString &name)> confirm);

signals:
    void openRequested(const QString &dashboard);

private:
    QString selected() const;
    void deleteSelected();

    mirante::DashboardStore &m_store;
    SessionLayouts *m_layouts; // for those that are exported and imported
    std::function<bool(const QString &)> m_isOpen;
    std::function<bool(const QString &)> m_confirm;
    QListWidget *m_list = nullptr;
    QList<QPushButton *> m_forOne; // need a selected dashboard
};

} // namespace highraven
