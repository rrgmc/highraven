#pragma once

#include "ui/data/SessionListModel.h"
#include "ui/rows/RowDrawing.h"

#include <QList>

#include <vector>

namespace highraven
{

// What a session belongs to, as quiet texts in columns at the right end of a line. They are for the
// lists with a line for everything that happened, where pills on each would drown what it says.
namespace fieldcolumns
{

// The fields that have a column: always the project, then those asked for. One that a session has
// nothing for stays, with an empty text, so that the columns line up.
std::vector<SessionField> pick(const std::vector<SessionField> &all,
                               const QList<GroupLevel> &columns);

// Places the columns that leave the rest of the line at least so many letters. The last ones are
// left out first. Call it before anything whose width differs from line to line.
void add(RowLine &line, const RowStyle &style, const std::vector<SessionField> &fields,
         int lettersLeft);

// The title, and all that the session belongs to.
QString toolTip(const QString &title, const std::vector<SessionField> &all);

} // namespace fieldcolumns

} // namespace highraven
