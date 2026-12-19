#pragma once

#include "protocol/SessionFilter.h"

#include <QWidget>

class QComboBox;
class QFormLayout;

namespace highraven
{

class CollectorData;
class ValueChip;

// The filter of a panel (docs/design.md, "Panel settings"): for each field the values that there
// are, each of which can be asked for or left out. A value that no session has any more stays, and
// is marked.
class FilterForm : public QWidget
{
    Q_OBJECT

public:
    FilterForm(const CollectorData &collector, const SessionFilter &filter,
               QWidget *parent = nullptr);

    SessionFilter filter() const;
    void clear();

signals:
    void changed();

private:
    struct Value {
        QString value;
        QString text;
    };
    struct Field {
        SessionFilter::Field SessionFilter::*member;
        QList<ValueChip *> chips;
    };

    void addField(const QString &name, const QString &objectName, QList<Value> values,
                  SessionFilter::Field SessionFilter::*member);

    SessionFilter m_filter; // as it was given
    QFormLayout *m_form = nullptr;
    QList<Field> m_fields;
    QComboBox *m_age = nullptr;
};

} // namespace highraven
