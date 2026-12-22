#pragma once

#include "protocol/SessionFilter.h"

#include <QDialog>

namespace highraven
{

class CollectorData;
class DashboardStore;
class FilterForm;

// The filter of a whole dashboard, which narrows each of its panels on top of the panel's own.
class DashboardFilterDialog : public QDialog
{
    Q_OBJECT

public:
    DashboardFilterDialog(const CollectorData &collector, const SessionFilter &filter,
                          QWidget *parent = nullptr);

    SessionFilter filter() const;

    // Asks for it, and stores it.
    static void edit(DashboardStore &store, const QString &dashboard,
                     const CollectorData &collector, QWidget *parent);

private:
    FilterForm *m_form = nullptr;
};

} // namespace highraven
