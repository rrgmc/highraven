#include "ui/rows/SessionLines.h"

#include <algorithm>
#include <utility>

namespace highraven::sessionlines
{

namespace
{

bool hasQuestion(const Session &session)
{
    return (session.state == SessionState::NeedsInput || session.asksMeanwhile()) &&
           session.needs && !SessionParts::askedLine(*session.needs).isEmpty();
}

// It has the place of the summary, and goes with it where the look hides that. Mine says more than
// the agent's, also than what its list says it does now.
bool hasNote(const Session &session, const SessionLook &look)
{
    return look.summary && session.attention && !session.attention->note.isEmpty();
}

// What its list says it does now says more than what it had done.
bool hasSummary(const Session &session, const SessionLook &look,
                const std::optional<ShownProgress> &progress)
{
    const bool saysStep = look.showsStep() && progress && progress->hasTasks();
    return look.summary && !session.summary.isEmpty() && !saysStep;
}

// Whether a narrow list needs a line for the pills and the numbers. The category, or a context that
// is nearly full, has room beside the title.
bool hasDetails(const SessionRow &row, const SessionLook &look, Time now)
{
    using Context = SessionLook::Context;
    const Session &session = row.session->session;
    const bool hasContext = session.tokens && session.tokens->context > 0;
    return look.workingTime || !row.fields.empty() ||
           (hasContext && look.context == Context::Pie) ||
           (hasPullsBeside(look) &&
            SessionParts::hasPulls(session, SessionParts::RepoLook(look), now));
}

} // namespace

std::optional<ShownProgress> progressOf(const Session &session, const SessionLook &look, Time now)
{
    if (!look.hasProgressLine())
        return std::nullopt;
    const auto progress = session.shownProgress(now);
    // Without its step there has to be a number.
    if (progress && !look.showsStep() && !SessionParts::hasProgressNumbers(*progress))
        return std::nullopt;
    return progress;
}

std::optional<int> progressColumnFrom(const SessionLook &look)
{
    if (look.progress != SessionLook::Progress::Numbers)
        return std::nullopt;
    int needed = kWideFrom;
    // Beside a title that would be cut to a few letters, the column is not worth its room. The
    // account is not counted, as its pill shows only when there are several.
    if (!look.isTitleBelow()) {
        using Field = SessionLook::Field;
        for (const Field field : {look.project, look.agent, look.machine})
            needed += field == Field::Name ? 100 : field == Field::Icon ? 40 : 0;
        if (look.projectPlace == SessionLook::ProjectPlace::Picture)
            needed += 30;
        if (look.context != SessionLook::Context::Hidden)
            needed += 70;
        if (look.workingTime)
            needed += 90;
    }
    return needed;
}

RowForm formOf(const SessionLook &look, int viewWidth)
{
    const std::optional<int> from = progressColumnFrom(look);
    return {.isNarrow = viewWidth < kWideFrom, .hasProgressColumn = from && viewWidth >= *from};
}

std::optional<ShownProgress> progressInColumn(const Session &session, const SessionLook &look,
                                              Time now)
{
    if (const auto progress = progressOf(session, look, now);
        progress && SessionParts::hasProgressNumbers(*progress))
        return progress;
    return SessionParts::unfinishedProgress(session, now);
}

bool hasPullsBeside(const SessionLook &look)
{
    return look.pulls != SessionLook::Pulls::Hidden && look.pulls != SessionLook::Pulls::Summary &&
           look.branches == SessionLook::Branches::Hidden;
}

std::vector<SessionLine> linesOf(const SessionRow &row, const SessionLook &look,
                                 const RowForm &form, Time now)
{
    using Kind = SessionLine::Kind;
    const Session &session = row.session->session;
    std::vector<SessionLine> lines;
    lines.reserve(8);
    if (look.isTitleBelow()) {
        lines.push_back({Kind::Status});
        lines.push_back({Kind::Title});
    } else {
        lines.push_back({Kind::Head});
        if (form.isNarrow && hasDetails(row, look, now))
            lines.push_back({Kind::Details});
    }
    if (hasQuestion(session))
        lines.push_back({Kind::Question});
    if (!SessionParts::failureLine(session, now).isEmpty())
        lines.push_back({Kind::Failure});
    const auto progress = progressOf(session, look, now);
    if (progress && !form.hasProgressColumn)
        lines.push_back({Kind::Progress});
    else if (progress && look.showsStep() && !progress->step.isEmpty())
        lines.push_back({Kind::Step});
    if (hasNote(session, look))
        lines.push_back({Kind::Note});
    else if (hasSummary(session, look, progress))
        lines.push_back({Kind::Summary});
    if (look.pulls == SessionLook::Pulls::Summary && SessionParts::hasPullsSummary(session, now))
        lines.push_back({Kind::Pulls});
    const SessionParts::RepoLook repos(look);
    if (look.branches == SessionLook::Branches::All) {
        const int count = SessionParts::repoLines(session, repos, now);
        for (int i = 0; i < count; ++i)
            lines.push_back({Kind::Repository, i});
    } else if (const auto most = look.mostBranches()) {
        SessionParts::RepoPick pick = SessionParts::pickRepos(session, repos, *most, now);
        for (const int index : pick.shown)
            lines.push_back({Kind::Repository, index});
        if (!pick.rest.empty())
            lines.back().rest = std::move(pick.rest);
    }
    return lines;
}

int paddingOf(const RowsLook &look)
{
    switch (look.spacing) {
    case RowsLook::Spacing::Tight:
        break;
    case RowsLook::Spacing::Medium:
        return kPadding + 3;
    case RowsLook::Spacing::Wide:
        return kPadding + 6;
    }
    return kPadding;
}

int heightOf(const SessionLine &line, const RowStyle &style)
{
    // The title is of the usual size, and all the rest is small.
    return line.kind == SessionLine::Kind::Head || line.kind == SessionLine::Kind::Title
               ? style.lineHeight()
               : style.smallLineHeight();
}

int heightOf(const std::vector<SessionLine> &lines, const RowsLook &look, const RowStyle &style)
{
    int height = 2 * paddingOf(look);
    for (const SessionLine &line : lines)
        height += heightOf(line, style);
    return height;
}

int heightForAll(const std::vector<SessionLine> &lines, const RowsLook &look, const RowStyle &style)
{
    int height = 2 * paddingOf(look);
    for (const SessionLine &line : lines) {
        if (line.kind != SessionLine::Kind::Repository && line.kind != SessionLine::Kind::Question)
            height += heightOf(line, style);
    }
    return height;
}

} // namespace highraven::sessionlines
