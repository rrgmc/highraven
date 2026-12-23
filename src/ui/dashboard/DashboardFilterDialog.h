#pragma once

#include "ui/sessions/FilterDialog.h"

namespace highraven
{

class DashboardStore;

// The filter of a whole dashboard, which narrows each of its panels on top of the panel's own.
class DashboardFilterDialog : public FilterDialog
{
    Q_OBJECT

public:
    DashboardFilterDialog(const CollectorData &collector, const SessionFilter &filter,
                          QWidget *parent = nullptr);

    // Asks for it, and stores it.
    static void edit(DashboardStore &store, const QString &dashboard,
                     const CollectorData &collector, QWidget *parent);
};

} // namespace highraven
