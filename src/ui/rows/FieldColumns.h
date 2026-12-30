#pragma once

#include "ui/data/RowModel.h"
#include "ui/data/SessionContext.h"
#include "ui/rows/FieldPills.h"

#include <QFont>
#include <QObject>

#include <functional>
#include <optional>
#include <vector>

namespace highraven
{

// What sessions belong to, as pills in columns at the right end of the lines of a list: the project
// always, then what is asked for. Each column is as wide as its widest pill.
class FieldColumns : public QObject
{
    Q_OBJECT

public:
    using Fields = std::vector<SessionField>;

    // `all` gives the fields of all rows of the model.
    FieldColumns(const RowModel &model, const SessionContext &context, std::function<Fields()> all,
                 QObject *parent);

    // Those that show beside the project.
    void setShown(const QList<GroupLevel> &levels);

    // Places the columns that leave the rest of the line at least so many letters. The last ones
    // are left out first. Call it before anything whose width differs from line to line.
    void add(RowLine &line, const RowStyle &style, const Fields &fields, int lettersLeft) const;

    // The title, and all that the session belongs to.
    static QString toolTip(const QString &title, const Fields &fields);

private:
    void forget() { m_columns.reset(); }

    const SessionContext &m_context;
    const std::function<Fields()> m_all;
    QList<GroupLevel> m_shown;
    // Until the rows, the looks or the font change.
    mutable std::optional<std::vector<FieldPills::Column>> m_columns;
    mutable QFont m_font;
};

} // namespace highraven
