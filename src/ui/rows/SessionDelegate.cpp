#include "ui/rows/SessionDelegate.h"

#include "ui/data/Texts.h"
#include "ui/rows/FieldPills.h"
#include "ui/rows/SessionParts.h"

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kPadding = 4; // above and below the lines
constexpr int kLeft = 11;
constexpr int kRight = 10;
constexpr int kIndent = 14;
constexpr int kNarrow = 600;
constexpr int kTiny = 280;        // the state is only a dot
constexpr int kLeastOptions = 60; // for the answers after a question
constexpr int kMeterWidth = 34;
constexpr int kMeterHeight = 5;

bool hasQuestion(const Session &session)
{
    return (session.state == SessionState::NeedsInput || session.asksMeanwhile()) &&
           session.needs && !SessionParts::askedLine(*session.needs).isEmpty();
}

bool hasStep(const SessionRow &row)
{
    return row.showsTasks && SessionParts::currentStep(row.session->session);
}

// What it does now says more than what it had done.
bool hasSummary(const SessionRow &row)
{
    return row.showsSummary && !row.session->session.summary.isEmpty() && !hasStep(row);
}

SessionParts::Repos reposOf(const SessionRow &row)
{
    return row.showsPulls ? SessionParts::Repos::Active : SessionParts::Repos::Places;
}

// The lines of its repositories and branches, unless the list hides them.
int repoLines(const SessionRow &row)
{
    return row.showsRepositories ? SessionParts::repoLines(row.session->session, reposOf(row)) : 0;
}

// Its pull requests are beside the title when they have no line to be in.
bool hasPullsBeside(const SessionRow &row)
{
    return row.showsPulls && !row.showsRepositories;
}

// Under the title, so that the titles and what belongs to them are one block.
int textLeft(const SessionRow &row)
{
    return kLeft + row.depth * kIndent;
}

} // namespace

SessionDelegate::SessionDelegate(const SessionListModel &model, const CollectorData &data,
                                 QObject *parent)
    : RowDelegate(parent), m_model(model), m_data(data)
{
}

int SessionDelegate::heightOf(const QModelIndex &index, int viewWidth, const RowStyle &style) const
{
    const SessionRow *row = m_model.at(index);
    if (!row)
        return 0;
    if (row->isGroup)
        return style.lineHeight() + 2 * kPadding;
    const Session &session = row->session->session;
    const int small = (viewWidth < kNarrow ? 1 : 0) + (hasQuestion(session) ? 1 : 0) +
                      (hasStep(*row) || hasSummary(*row) ? 1 : 0) + repoLines(*row);
    return 2 * kPadding + style.lineHeight() + small * style.smallLineHeight();
}

RowDrawing SessionDelegate::arrange(const QModelIndex &index, int width, int viewWidth,
                                    const RowStyle &style) const
{
    RowDrawing drawing;
    const SessionRow *row = m_model.at(index);
    if (!row)
        return drawing;
    drawing.height = heightOf(index, viewWidth, style);
    if (row->isGroup)
        arrangeGroup(drawing, *row, width, style);
    else
        arrangeSession(drawing, *row, width, viewWidth < kNarrow, style);
    return drawing;
}

void SessionDelegate::arrangeGroup(RowDrawing &drawing, const SessionRow &row, int width,
                                   const RowStyle &style) const
{
    drawing.isHeading = true;
    RowLine line(drawing, style, kLeft + row.depth * kIndent - 3, width - kRight, kPadding,
                 style.lineHeight());
    if (RowPart *arrow = line.shape(RowPart::Kind::Arrow, 10, 10))
        arrow->share = row.isCollapsed ? 0 : 1;
    if (!row.colour.isEmpty())
        line.dot(QColor(row.colour));
    if (row.isPinned) {
        if (RowPart *pin = line.icon(icons::Icon::Pin, Look::Dim))
            pin->toolTip = tr("Pinned to the top");
    }
    // The counts matter more than the end of a long name.
    const QString count = QString::number(row.count);
    int needed = style.width(count, Look::Dim) + RowLine::kGap;
    const QString waiting = row.needsInput > 0 ? texts::needInput(row.needsInput) : QString();
    const QString stuck = row.stuck > 0 ? tr("%1 possibly stuck").arg(row.stuck) : QString();
    for (const QString &badge : {waiting, stuck}) {
        if (!badge.isEmpty())
            needed += line.badgeWidth(badge) + RowLine::kGap;
    }
    if (RowPart *label =
            line.text(row.label, Look::Strong, std::max(line.room() / 2, line.room() - needed)))
        label->toolTip = row.label;
    line.text(count, Look::Dim);
    if (!waiting.isEmpty())
        line.badge(waiting, rowcolours::attention);
    if (!stuck.isEmpty())
        line.badge(stuck, rowcolours::neutral);
}

void SessionDelegate::arrangeSession(RowDrawing &drawing, const SessionRow &row, int width,
                                     bool isNarrow, const RowStyle &style) const
{
    const KnownSession &known = *row.session;
    const Session &session = known.session;
    const Time now = m_data.asOf();
    drawing.isFaded = session.stale || session.state == SessionState::Ended;
    if (session.state == SessionState::Error || SessionParts::isBlocked(session))
        drawing.edge = rowcolours::bad;
    else if (session.state == SessionState::NeedsInput)
        drawing.edge = session.mayNeedInput() ? rowcolours::guess : rowcolours::attention;

    const int left = textLeft(row);
    const int right = width - kRight;
    int top = kPadding;
    RowLine line(drawing, style, left, right, top, style.lineHeight());
    top += style.lineHeight();

    if (RowPart *age = line.column(texts::age(session.lastEventAt, now), Look::SmallDim,
                                   style.width(u"59 min"_s, Look::SmallDim)))
        age->toolTip = tr("Last activity: %1").arg(texts::fullMoment(session.lastEventAt));

    // Working time and the context, at the right of the first line, or of the second.
    const auto numbers = [&](RowLine &into) {
        const WorkTimes times = timesAt(known, now);
        if (RowPart *worked = into.column(texts::duration(times.worked), Look::SmallDim,
                                          style.width(u"23 h 59 min"_s, Look::SmallDim)))
            worked->toolTip = SessionParts::timesToolTip(times);
        const int countWidth = style.width(u"999k"_s, Look::SmallDim);
        // Where a number never comes, a dash says so: an empty place looks like none yet.
        const auto missing = [&](const QString &why, int columnWidth) {
            RowPart *part = into.column(why.isEmpty() ? QString() : QStringLiteral(u"\u2013"),
                                        Look::SmallFaint, isNarrow ? 0 : columnWidth);
            if (part)
                part->toolTip = why;
        };
        if (!session.tokens || session.tokens->context <= 0) {
            missing(SessionParts::noTokens(session), countWidth);
            missing({}, kMeterWidth);
            return;
        }
        const Tokens &tokens = *session.tokens;
        const QString toolTip = SessionParts::tokensToolTip(session);
        const QColor colour = SessionParts::contextColour(tokens);
        if (RowPart *count =
                into.column(texts::count(tokens.context), Look::SmallDim, countWidth)) {
            count->toolTip = toolTip;
            if (colour != rowcolours::neutral)
                count->colour = colour;
        }
        if (tokens.window <= 0) {
            missing(SessionParts::noWindow(session), kMeterWidth);
            return;
        }
        if (RowPart *meter = into.columnShape(RowPart::Kind::Meter, kMeterWidth, kMeterHeight)) {
            meter->toolTip = toolTip;
            meter->colour = colour;
            meter->share = std::clamp(qreal(tokens.context) / qreal(tokens.window), 0.0, 1.0);
        }
    };
    if (!isNarrow)
        numbers(line);

    if (width >= kTiny)
        SessionParts::addStatus(line, session, now,
                                isNarrow ? SessionParts::AgentState::Dot
                                         : SessionParts::AgentState::Badge);
    else {
        if (RowPart *dot = line.dot(SessionParts::statusColour(session)))
            dot->toolTip = SessionParts::statusToolTip(session, now);
        SessionParts::addAfterWork(line, session, now, SessionParts::AgentState::Dot);
    }

    // The title gives way to what stands after it, as far as a third of the room.
    std::vector<SessionParts::Tag> tags = SessionParts::tagsOf(session);
    if (const auto unfinished = SessionParts::unfinishedTag(session, now);
        unfinished && row.showsTasks)
        tags.push_back(*unfinished);
    const bool showsCategory = row.showsCategory && session.category.id != 0;
    if (showsCategory && !isNarrow)
        tags.push_back(SessionParts::categoryTag(session.category));

    int needed = 0;
    for (const SessionParts::Tag &tag : tags)
        needed += line.badgeWidth(tag.text) + RowLine::kGap;
    const int pulls =
        !isNarrow && hasPullsBeside(row) ? SessionParts::pullsWidth(session, now, style) : 0;
    needed += pulls;
    const bool showsFields = !isNarrow && !row.fields.empty();
    if (showsFields)
        needed += std::min(FieldPills::width(line, row.fields), line.room() / 3) + RowLine::kGap;
    const QString title = session.title.isEmpty() ? tr("(no title)") : session.title;
    if (RowPart *text =
            line.text(title, Look::Strong, std::max(line.room() / 3, line.room() - needed)))
        text->toolTip = title;
    for (const SessionParts::Tag &tag : tags)
        SessionParts::addTag(line, tag);
    if (pulls > 0)
        SessionParts::addPulls(line, session, now);
    if (showsFields)
        FieldPills::add(line, row.fields);

    const auto nextLine = [&] {
        RowLine next(drawing, style, left, right, top, style.smallLineHeight());
        top += style.smallLineHeight();
        return next;
    };
    if (isNarrow) {
        RowLine second = nextLine();
        numbers(second);
        if (showsCategory)
            SessionParts::addTag(second, SessionParts::categoryTag(session.category));
        if (hasPullsBeside(row))
            SessionParts::addPulls(second, session, now);
        FieldPills::add(second, row.fields);
    }
    if (hasQuestion(session)) {
        RowLine question = nextLine();
        const int side = style.metrics(Look::Small).height();
        // One that can wait does not stand out.
        const bool canWait = session.asksMeanwhile();
        if (RowPart *mark = question.shape(RowPart::Kind::Question, side, side))
            mark->colour = canWait ? rowcolours::neutral : rowcolours::attention;
        if (RowPart *text = question.text(SessionParts::askedLine(*session.needs),
                                          canWait ? Look::SmallDim : Look::Small)) {
            text->toolTip = SessionParts::askedInFull(*session.needs);
            if (canWait)
                text->toolTip += "\n\n"_L1 + SessionParts::whyItCanWait();
            else
                text->colour = rowcolours::attention;
        }
        // The question goes first, so they get only the room that it leaves.
        const QStringList &options = session.needs->options;
        if (!options.isEmpty() && question.room() > kLeastOptions) {
            if (RowPart *text = question.text(options.join(u" · "_s), Look::SmallDim))
                text->toolTip = SessionParts::askedInFull(*session.needs);
        }
    }
    if (hasStep(row)) {
        RowLine step = nextLine();
        SessionParts::addStep(step, session, now);
    }
    if (hasSummary(row)) {
        RowLine summary = nextLine();
        const bool isOld = session.isSummaryOutdated();
        const QString age = texts::age(session.summaryAt, now);
        const QString manual =
            session.summarySource == SummarySource::Manual ? tr("manual") : QString();
        int beside = style.width(age, Look::SmallFaint) + RowLine::kGap;
        if (!manual.isEmpty())
            beside += summary.badgeWidth(manual) + RowLine::kGap;
        if (RowPart *text =
                summary.text(session.summary.simplified(),
                             isOld ? Look::SmallFaint : Look::SmallDim, summary.room() - beside)) {
            text->toolTip = session.summary;
            if (isOld)
                text->toolTip += "\n\n"_L1 + tr("It was asked something else since.");
        }
        if (RowPart *text = summary.text(age, Look::SmallFaint))
            text->toolTip = tr("Summary of %1").arg(texts::fullMoment(session.summaryAt));
        if (!manual.isEmpty()) {
            if (RowPart *badge = summary.badge(manual, rowcolours::neutral))
                badge->toolTip = tr("This summary was asked for");
        }
    }
    const int repos = repoLines(row);
    for (int i = 0; i < repos; ++i) {
        RowLine repo = nextLine();
        SessionParts::addRepoLine(repo, session, reposOf(row), i, now);
    }
}

} // namespace highraven
