#pragma once

#include "protocol/SessionFilter.h"

#include <QDialog>

namespace highraven
{

class CollectorData;
class FilterForm;

// Asks for a filter that is no panel's, all of it on one page. The caller gives the title.
class FilterDialog : public QDialog
{
    Q_OBJECT

public:
    // `about` says what the filter is for.
    FilterDialog(const CollectorData &collector, const SessionFilter &filter, const QString &about,
                 QWidget *parent = nullptr);

    SessionFilter filter() const;

private:
    FilterForm *m_form = nullptr;
};

} // namespace highraven
