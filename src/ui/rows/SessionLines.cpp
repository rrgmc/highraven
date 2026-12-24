#include "ui/rows/SessionLines.h"

namespace highraven::sessionlines
{

namespace
{

bool hasQuestion(const Session &session)
{
    return (session.state == SessionState::NeedsInput || session.asksMeanwhile()) &&
           session.needs && !SessionParts::askedLine(*session.needs).isEmpty();
}

// What its list says it does now says more than what it had done.
bool hasSummary(const Session &session, const SessionLook &look,
                const std::optional<ShownProgress> &progress)
{
    return look.summary && !session.summary.isEmpty() && (!progress || progress->isReport);
}

} // namespace

std::optional<ShownProgress> progressOf(const Session &session, const SessionLook &look)
{
    return look.progress == SessionLook::Progress::Bar ? session.shownProgress() : std::nullopt;
}

SessionParts::Repos reposOf(const SessionLook &look)
{
    return look.pulls == SessionLook::Pulls::All ? SessionParts::Repos::Active
                                                 : SessionParts::Repos::Places;
}

bool hasPullsBeside(const SessionLook &look)
{
    return look.pulls == SessionLook::Pulls::All &&
           look.repositories == SessionLook::Repositories::Hidden;
}

std::vector<SessionLine> linesOf(const Session &session, const SessionLook &look, bool isNarrow,
                                 Time now)
{
    using Kind = SessionLine::Kind;
    std::vector<SessionLine> lines;
    lines.reserve(8);
    if (look.title == SessionLook::Title::Below) {
        lines.push_back({Kind::Status});
        lines.push_back({Kind::Title});
    } else {
        lines.push_back({Kind::Head});
        if (isNarrow)
            lines.push_back({Kind::Details});
    }
    if (hasQuestion(session))
        lines.push_back({Kind::Question});
    if (!SessionParts::failureLine(session, now).isEmpty())
        lines.push_back({Kind::Failure});
    const auto progress = progressOf(session, look);
    if (progress)
        lines.push_back({Kind::Progress});
    if (hasSummary(session, look, progress))
        lines.push_back({Kind::Summary});
    const int repositories = look.repositories == SessionLook::Repositories::All
                                 ? SessionParts::repoLines(session, reposOf(look), now)
                                 : 0;
    for (int i = 0; i < repositories; ++i)
        lines.push_back({Kind::Repository, i});
    return lines;
}

int heightOf(const SessionLine &line, const RowStyle &style)
{
    // The title is of the usual size, and all the rest is small.
    return line.kind == SessionLine::Kind::Head || line.kind == SessionLine::Kind::Title
               ? style.lineHeight()
               : style.smallLineHeight();
}

int heightOf(const std::vector<SessionLine> &lines, const RowStyle &style)
{
    int height = 2 * kPadding;
    for (const SessionLine &line : lines)
        height += heightOf(line, style);
    return height;
}

} // namespace highraven::sessionlines
