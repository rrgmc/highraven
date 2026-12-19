#include "ui/rows/SessionDelegate.h"

#include "ui/data/Texts.h"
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
constexpr int kTiny = 280; // the state is only a dot
constexpr int kMeterWidth = 34;
constexpr int kMeterHeight = 5;

bool hasQuestion(const Session &session)
{
    return session.state == SessionState::NeedsInput && session.needs &&
           !session.needs->message.isEmpty();
}

bool hasSummary(const SessionRow &row)
{
    return row.showsSummary && !row.session->session.summary.isEmpty();
}

struct FieldLook {
    icons::Icon icon;
    QColor colour;
    QString toolTip;
};

FieldLook lookOf(const SessionField &field)
{
    switch (field.level) {
    case GroupLevel::Machine:
        return {icons::Icon::Machine, rowcolours::machine,
                SessionDelegate::tr("Machine: %1").arg(field.text)};
    case GroupLevel::Account:
        return {icons::Icon::Account, rowcolours::account,
                SessionDelegate::tr("Account: %1").arg(field.text)};
    case GroupLevel::Project:
    case GroupLevel::Category:
    case GroupLevel::State:
    case GroupLevel::Agent:
        break;
    }
    return {icons::Icon::Project, rowcolours::project,
            SessionDelegate::tr("Project: %1").arg(field.text)};
}

constexpr int kFieldGap = 4;

int fieldsWidth(const RowLine &line, const std::vector<SessionField> &fields)
{
    int width = 0;
    for (const SessionField &field : fields)
        width += line.pillWidth(field.text) + kFieldGap;
    return fields.empty() ? 0 : width - kFieldGap;
}

// The width that the first `count` of them may have so that all fit: only the long ones are cut.
int widestField(const RowLine &line, const std::vector<SessionField> &fields, int count)
{
    std::vector<int> widths;
    for (int i = 0; i < count; ++i)
        widths.push_back(line.pillWidth(fields[size_t(i)].text));
    std::ranges::sort(widths);
    int left = line.room() - (count - 1) * kFieldGap;
    for (int i = 0; i < count; ++i) {
        const int share = left / (count - i);
        if (widths[size_t(i)] > share)
            return share;
        left -= widths[size_t(i)];
    }
    return line.room(); // nothing is cut
}

// When there is no room to say anything in each, the last ones are left out.
void addFields(RowLine &line, const std::vector<SessionField> &fields)
{
    for (int count = int(fields.size()); count > 0; --count) {
        const int widest = widestField(line, fields, count);
        if (widest < line.leastPillWidth() && count > 1)
            continue;
        for (int i = 0; i < count; ++i) {
            const SessionField &field = fields[size_t(i)];
            const FieldLook look = lookOf(field);
            if (RowPart *pill = line.pill(field.text, look.icon, look.colour, widest)) {
                pill->toolTip = look.toolTip;
                line.skip(kFieldGap - RowLine::kGap);
            }
        }
        return;
    }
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
                      (hasSummary(*row) ? 1 : 0) + SessionParts::repoLines(session);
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
    const bool hasFailed = hasFailingChecks(session.forge);
    drawing.isFaded = session.stale || session.state == SessionState::Ended;
    if (session.state == SessionState::Error || hasFailed)
        drawing.edge = rowcolours::bad;
    else if (session.state == SessionState::NeedsInput)
        drawing.edge = rowcolours::attention;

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
        if (!session.tokens || session.tokens->context <= 0) {
            into.column({}, Look::SmallDim, isNarrow ? 0 : countWidth);
            into.column({}, Look::SmallDim, isNarrow ? 0 : kMeterWidth);
            return;
        }
        const Tokens &tokens = *session.tokens;
        const QString toolTip = SessionParts::tokensToolTip(tokens);
        const QColor colour = SessionParts::contextColour(tokens);
        if (RowPart *count =
                into.column(texts::count(tokens.context), Look::SmallDim, countWidth)) {
            count->toolTip = toolTip;
            if (colour != rowcolours::neutral)
                count->colour = colour;
        }
        if (tokens.window <= 0) {
            into.column({}, Look::SmallDim, isNarrow ? 0 : kMeterWidth);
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

    const QColor stateColour = colourOf(session.state);
    if (RowPart *state = width < kTiny ? line.dot(stateColour)
                                       : line.badge(texts::state(session.state), stateColour))
        state->toolTip = SessionParts::stateToolTip(session);

    // The title gives way to what stands after it, as far as a third of the room.
    std::vector<SessionParts::Tag> tags = SessionParts::tagsOf(session);
    const bool showsCategory = row.showsCategory && session.category.id != 0;
    if (showsCategory && !isNarrow)
        tags.push_back(SessionParts::categoryTag(session.category));

    int needed = 0;
    for (const SessionParts::Tag &tag : tags)
        needed += line.badgeWidth(tag.text) + RowLine::kGap;
    const bool showsFields = !isNarrow && !row.fields.empty();
    if (showsFields)
        needed += std::min(fieldsWidth(line, row.fields), line.room() / 3) + RowLine::kGap;
    const QString title = session.title.isEmpty() ? tr("(no title)") : session.title;
    if (RowPart *text =
            line.text(title, Look::Strong, std::max(line.room() / 3, line.room() - needed)))
        text->toolTip = title;
    for (const SessionParts::Tag &tag : tags)
        SessionParts::addTag(line, tag);
    if (showsFields)
        addFields(line, row.fields);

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
        addFields(second, row.fields);
    }
    if (hasQuestion(session)) {
        RowLine question = nextLine();
        const int side = style.metrics(Look::Small).height();
        question.shape(RowPart::Kind::Question, side, side);
        if (RowPart *text = question.text(session.needs->message.simplified(), Look::Small)) {
            text->toolTip = session.needs->message;
            text->colour = rowcolours::attention;
        }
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
    const int repos = SessionParts::repoLines(session);
    for (int i = 0; i < repos; ++i) {
        RowLine repo = nextLine();
        SessionParts::addRepoLine(repo, session, i, now);
    }
}

} // namespace highraven
