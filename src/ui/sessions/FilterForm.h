#pragma once

#include "mirante/look/Card.h"
#include "protocol/Attention.h"
#include "protocol/SessionFilter.h"
#include "ui/rows/RowDrawing.h"
#include "ui/sessions/ValueChip.h"

#include <functional>

class QComboBox;

namespace highraven
{

class CollectorData;

// The filter of a panel (docs/design.md, "Panel settings"): for each field the values that there
// are, each of which can be asked for or left out. A value that no session has any more stays, and
// is marked.
class FilterForm : public mirante::CardForm
{
    Q_OBJECT

public:
    // How things go (the state, whether something happens now, the status, what I said of it by
    // hand, and when it was last active), and where: the category, the project, the machine, the
    // account and the agent.
    enum class Part { All, Status, Place };

    FilterForm(const CollectorData &collector, const SessionFilter &filter,
               QWidget *parent = nullptr);
    // Of one part. The other stays as it is in the filter.
    FilterForm(const CollectorData &collector, const SessionFilter &filter, Part part,
               QWidget *parent = nullptr);
    // Of one field alone, without its name. The others stay as they are in the filter.
    FilterForm(const CollectorData &collector, const SessionFilter &filter,
               SessionFilter::Field SessionFilter::*only, QWidget *parent = nullptr);

    SessionFilter filter() const;
    // Puts what is chosen here into a filter, and leaves its other fields.
    void writeTo(SessionFilter &filter) const;
    // Adds "Hidden", the archived sessions, to the statuses, for a session list. They are left out
    // at first. A
    // SessionFilter knows nothing of them (SessionListSettings).
    void offerArchived(ValueChip::Choice choice);
    ValueChip::Choice archived() const;
    bool isEmpty() const; // nothing is chosen here
    void clear();

signals:
    void changed();

private:
    struct Value {
        QString value;
        QString text;
        QColor dot;
        Symbol symbol = Symbol::Circle;
        QString fullText = {}; // where the text is short
    };
    struct Field {
        SessionFilter::Field SessionFilter::*member;
        QList<ValueChip *> chips;
    };

    FilterForm(const CollectorData &collector, const SessionFilter &filter,
               SessionFilter::Field SessionFilter::*only, Part part, QWidget *parent);
    bool has(SessionFilter::Field SessionFilter::*member) const;
    void addAge();
    void addAttention(const AttentionChoices &choices);
    // `nameOf` is for a value of the filter that is not among these. Without it, that shows as it
    // is.
    void addField(const QString &name, const QString &objectName, QList<Value> values,
                  SessionFilter::Field SessionFilter::*member,
                  const std::function<QString(const QString &)> &nameOf = {});

    SessionFilter m_filter; // as it was given
    const CollectorData &m_collector;
    SessionFilter::Field SessionFilter::*const m_only; // null for all of the part
    const Part m_part;
    QList<Field> m_fields;
    QComboBox *m_age = nullptr;
    ValueChip *m_archived = nullptr;
};

} // namespace highraven
