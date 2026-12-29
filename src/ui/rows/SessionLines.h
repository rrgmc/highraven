#pragma once

#include "protocol/Session.h"
#include "ui/data/SessionListModel.h"
#include "ui/data/SessionLook.h"
#include "ui/rows/SessionParts.h"

#include <optional>
#include <vector>

namespace highraven
{

class RowStyle;

// One of the lines that the row of a session has, from top to bottom. Both the height of the row
// and what is drawn in it come from the list of these, so that the two always agree.
struct SessionLine {
    enum class Kind {
        Head,    // the status and the title, and in a wide list the pills and the numbers
        Status,  // the same without the title, which is on the next one
        Title,   // alone, with what stands after it
        Details, // the pills and the numbers of a narrow list, when it has more than fits above
        Question,
        Failure,
        Progress,
        Step, // what the progress is at, when its bar and numbers are in the column
        Note, // mine, in place of the summary
        Summary,
        Pulls, // all pull requests, summed up
        Repository
    };
    Kind kind = Kind::Head;
    int index = 0;              // of a repository
    std::vector<int> rest = {}; // of the last one: the repositories that are only counted

    bool operator==(const SessionLine &) const = default;
};

// What the rows of a list go by.
struct RowForm {
    bool isNarrow = false; // by the width of the list alone, so that all rows are alike
    // The bar and the numbers of the progress are in a column of the first line, not on a line.
    // That column also has how far a session came that stopped. A row whose title leaves it no room
    // does without, in a list where others have it.
    bool hasProgressColumn = false;

    bool operator==(const RowForm &) const = default;
};

namespace sessionlines
{

inline constexpr int kWideFrom = 600; // a list; a smaller one is narrow
// Of a list, before its titles are looked at.
RowForm formOf(const SessionLook &look, int viewWidth);
// How wide a list has to be for the column of the progress. Empty for a look that has none.
std::optional<int> progressColumnFrom(const SessionLook &look);

inline constexpr int kPadding = 4;   // above and below the lines of a row
int paddingOf(const RowsLook &look); // the same, with the space that the look asks for

// Of a session.
std::vector<SessionLine> linesOf(const SessionRow &row, const SessionLook &look,
                                 const RowForm &form, Time now);
int heightOf(const SessionLine &line, const RowStyle &style);
// Of the whole row.
int heightOf(const std::vector<SessionLine> &lines, const RowsLook &look, const RowStyle &style);
// What it asks of the others when all are to be as high. The branches do not count, as a session
// can have any number of them, nor does the question, as few sessions have one at a time.
int heightForAll(const std::vector<SessionLine> &lines, const RowsLook &look,
                 const RowStyle &style);

// What more than the lines themselves goes by.
// Its line of progress, unless the look has none, or it has nothing of what the look shows.
std::optional<ShownProgress> progressOf(const Session &session, const SessionLook &look, Time now);
// What the column shows: the bar and the numbers, so nothing for a report that has only text.
std::optional<ShownProgress> progressInColumn(const Session &session, const SessionLook &look,
                                              Time now);
// Its pull requests are beside the title when they have no line to be in.
bool hasPullsBeside(const SessionLook &look);

} // namespace sessionlines

} // namespace highraven
