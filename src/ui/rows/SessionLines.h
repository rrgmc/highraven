#pragma once

#include "protocol/Session.h"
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
        Details, // the pills and the numbers of a narrow list
        Question,
        Failure,
        Progress,
        Summary,
        Repository
    };
    Kind kind = Kind::Head;
    int index = 0; // of a repository

    bool operator==(const SessionLine &) const = default;
};

namespace sessionlines
{

inline constexpr int kPadding = 4; // above and below the lines

std::vector<SessionLine> linesOf(const Session &session, const SessionLook &look, bool isNarrow,
                                 Time now);
int heightOf(const SessionLine &line, const RowStyle &style);
int heightOf(const std::vector<SessionLine> &lines, const RowStyle &style); // of the whole row

// What more than the lines themselves goes by.
// Its line of progress, unless the look hides it.
std::optional<ShownProgress> progressOf(const Session &session, const SessionLook &look);
SessionParts::Repos reposOf(const SessionLook &look);
// Its pull requests are beside the title when they have no line to be in.
bool hasPullsBeside(const SessionLook &look);

} // namespace sessionlines

} // namespace highraven
