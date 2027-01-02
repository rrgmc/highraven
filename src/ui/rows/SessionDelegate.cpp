#include "ui/rows/SessionDelegate.h"

#include "mirante/look/Colors.h"
#include "ui/data/NoticeMarks.h"
#include "ui/data/Texts.h"
#include "ui/rows/BusyMotion.h"
#include "ui/rows/SessionLines.h"
#include "ui/rows/SessionParts.h"
#include "ui/style/IconLibrary.h"

#include <algorithm>
#include <chrono>
#include <cstddef>

namespace highraven
{

using namespace Qt::StringLiterals;
using namespace std::chrono_literals;
using sessionlines::kPadding;

namespace
{

constexpr int kLeft = 11;
constexpr int kRight = 10;
constexpr int kIndent = 14;
constexpr int kTiny = 280;        // the state is only a dot
constexpr int kLeastOptions = 60; // for the answers after a question
constexpr int kPieSize = 12;
constexpr int kWidestBar = 400; // a longer one crosses a wide list like a rule
// Of the column of the progress, where room is short.
constexpr int kLeastColumnBar = SessionParts::kLeastBar;
constexpr int kColumnBar = 100;
constexpr int kWideColumnBar = 200;
constexpr int kTabPadding = 12;     // at both ends of a group's tab
constexpr int kWidestTabName = 200; // a longer one is cut
constexpr int kTitleLetters = 40;   // that the status and the title keep, before what is in columns
constexpr int kStatusLetters = 26;  // that the status keeps when the title is below it
constexpr int kScrollBar = 20;      // with a frame, at most: heights cannot go by whether it shows

// Under the session that was active last. No state has this color.
const QColor kLatest{0x06, 0xb6, 0xd4};
// After its last activity it stays for this long, and then fades.
constexpr std::chrono::milliseconds kHighlighted = 15s;
constexpr std::chrono::milliseconds kFade = 2s;
constexpr std::chrono::milliseconds kFadeStep = 80ms;

// Of a session, with the picture of its project where the look has one.
int rowLeft(const SessionRow &row)
{
    return kLeft + row.depth * kIndent;
}

QString titleOf(const Session &session)
{
    return session.title.isEmpty() ? SessionDelegate::tr("(no title)") : session.title;
}

// The column of the last activity.
int ageWidth(const RowStyle &style)
{
    return style.width(u"59 min"_s, Look::SmallDim);
}

// The columns of the numbers, by their width: 0 for one that is left out.
struct NumberColumns {
    int meter = 0;
    int count = 0;
    int worked = 0;

    int width() const
    {
        int total = 0;
        for (const int column : {meter, count, worked})
            total += column > 0 ? column + RowLine::kGap : 0;
        return total;
    }

    // Leaves out those that have no room: the meter, the context and the working time, in this
    // order. A context that is nearly full stays, as it is worth more than the time.
    void fitInto(int room, bool keepsCount)
    {
        if (width() > room)
            meter = 0;
        if (width() > room && !keepsCount)
            count = 0;
        if (width() > room)
            worked = 0;
    }
};

} // namespace

struct SessionDelegate::HeadColumns {
    NumberColumns numbers;
    std::vector<FieldPills::Column> pills;
    int bar = 0;             // of the progress, 0 for none
    int progressNumbers = 0; // after it
    int forPills = 0;        // the most that the pills get
    int pillsStart = 0;      // of those that follow the status

    int progress() const { return bar > 0 ? bar + RowLine::kGap + progressNumbers : 0; }
};

SessionDelegate::SessionDelegate(const SessionRowModel &model, const SessionContext &context,
                                 QObject *parent)
    : RowDelegate(parent), m_model(model), m_context(context)
{
    connect(&model, &RowModel::updated, this, [this] {
        m_widest.reset();
        m_stripes.clear();
        m_hasPictures.reset();
        m_lines.clear();
        m_equalHeight.reset();
        m_progressColumn.reset();
        for (PillsStart &start : m_pillsStart)
            start.isMeasured = false;
        for (WidestNumbers &numbers : m_numbers)
            numbers.isMeasured = false;
    });
    // A view can ask for a height while the rows change.
    const auto forgetHeight = [this] {
        m_equalHeight.reset();
        m_progressColumn.reset();
    };
    const auto forgetLines = [this, forgetHeight] {
        m_lines.clear();
        forgetHeight();
    };
    connect(&model, &QAbstractItemModel::dataChanged, this, forgetHeight);
    connect(&model, &QAbstractItemModel::rowsInserted, this, forgetHeight);
    connect(&model, &QAbstractItemModel::rowsRemoved, this, forgetHeight);
    connect(&model, &QAbstractItemModel::modelReset, this, forgetHeight);
    connect(&model, &RowModel::aboutToUpdate, this, forgetLines);
    connect(&model, &SessionRowModel::lookChanged, this, [this, forgetLines] {
        forgetLines();
        for (PillsStart &start : m_pillsStart)
            start = {};
        for (WidestNumbers &numbers : m_numbers)
            numbers = {};
    });
    connect(&context, &SessionContext::clockTicked, this, [this, forgetLines] {
        forgetLines();
        for (WidestNumbers &numbers : m_numbers)
            numbers.isMeasured = false; // the time left goes on
    });
    connect(&context, &SessionContext::stateChanged, this, forgetLines);
    connect(&context, &SessionContext::looksChanged, this, [this, forgetHeight] {
        m_widest.reset();
        forgetHeight(); // other pills leave the titles other room
    });
}

const SessionDelegate::Widest &SessionDelegate::widest(const RowLine &line,
                                                       const RowStyle &style) const
{
    const QFont &font = style.font(Look::Small);
    if (!m_widest || m_widest->font != font) {
        const std::vector<SessionRow> &rows = m_model.rows();
        m_widest = {font, FieldPills::columnsOf(line, rows, m_context.looks()),
                    std::ranges::any_of(rows, [](const SessionRow &row) {
                        return row.session && SessionParts::isContextHigh(row.session->session);
                    })};
    }
    return *m_widest;
}

int SessionDelegate::widestStatus(bool isNarrow, const RowStyle &style) const
{
    constexpr int kAnyWidth = 100000;
    const SessionLook &look = m_model.look();
    const SymbolLook symbols = look.symbols();
    const auto agent = isNarrow ? SessionParts::AgentState::Dot : SessionParts::AgentState::Badge;
    const auto marks =
        look.isStatusSplit() ? SessionParts::Marks::Status : SessionParts::Marks::Both;
    const Time now = m_context.asOf();
    const auto widthOf = [&](const Session &session) {
        RowDrawing drawing;
        RowLine line(drawing, style, 0, kAnyWidth, 0, style.lineHeight());
        SessionParts::addStatus(line, session, now, agent, symbols, SessionParts::isBusy(session),
                                marks);
        return kAnyWidth - line.room();
    };
    // What sessions have most often, so that the pills do not move with each change.
    int widest = 0;
    using enum SessionState;
    for (const SessionState state : {NeedsInput, Error, Working, Background, Finished}) {
        Session usual;
        usual.state = state;
        usual.status = statusOf(usual);
        widest = std::max(widest, widthOf(usual));
    }
    for (const SessionRow &row : m_model.rows()) {
        if (row.session)
            widest = std::max(widest, widthOf(row.session->session));
    }
    return widest;
}

int SessionDelegate::pillsStart(bool isNarrow, int room, const RowStyle &style) const
{
    PillsStart &start = m_pillsStart[isNarrow ? 1 : 0];
    if (const QFont &font = style.font(Look::Small); start.font != font)
        start = {font};
    if (!start.isMeasured) {
        start.width = std::max(start.width, widestStatus(isNarrow, style));
        start.isMeasured = true;
    }
    return std::min(start.width, room / 2);
}

const SessionDelegate::WidestNumbers &SessionDelegate::widestNumbers(bool isInColumn,
                                                                     const RowStyle &style) const
{
    WidestNumbers &numbers = m_numbers[isInColumn ? 1 : 0];
    if (const QFont &font = style.font(Look::Small); numbers.font != font)
        numbers = {.font = font};
    if (numbers.isMeasured)
        return numbers;
    const SessionLook &look = m_model.look();
    const Time now = m_context.asOf();
    bool isNeeded = false;
    for (const SessionRow &row : m_model.rows()) {
        if (!row.session)
            continue;
        const Session &session = row.session->session;
        const auto progress = isInColumn ? sessionlines::progressInColumn(session, look, now)
                                         : sessionlines::progressOf(session, look, now);
        // On a line of their own, those without a bar have all of it.
        if (progress && (isInColumn || progress->percent || !progress->steps.isEmpty())) {
            isNeeded = true;
            const auto own = SessionParts::progressNumbers(style, *progress);
            numbers.together = std::max(numbers.together, own.width());
            numbers.places.widenTo(own);
        }
    }
    if (isInColumn && !isNeeded)
        numbers = {.font = numbers.font}; // no column
    numbers.isMeasured = true;
    return numbers;
}

int SessionDelegate::progressBarWidth(int room, int numbers) const
{
    const SessionLook &look = m_model.look();
    if (!look.wideBars)
        return 0;
    if (look.showsStep())
        return std::min(room / 2, kWidestBar);
    return std::min(room - numbers - RowLine::kGap, kWidestBar);
}

SessionDelegate::HeadColumns SessionDelegate::headColumns(const RowLine &line, int progressNumbers,
                                                          const RowStyle &style) const
{
    using Context = SessionLook::Context;
    const SessionLook &look = m_model.look();
    const Widest &all = widest(line, style);
    HeadColumns columns;
    columns.numbers = {kPieSize, style.width(u"999k"_s, Look::SmallDim),
                       style.width(u"23 h 59 min"_s, Look::SmallDim)};
    if (look.context == Context::Hidden || (look.context == Context::From80 && !all.isContextHigh))
        columns.numbers.count = columns.numbers.meter = 0;
    if (!look.workingTime)
        columns.numbers.worked = 0;
    const bool isBelow = look.isTitleBelow();
    // The pills that follow the status start at one place in all rows.
    const bool isAfterStatus = isBelow && look.pills == SessionLook::Pills::Left;
    if (isAfterStatus)
        columns.pillsStart = pillsStart(false, line.room(), style);
    const int letters =
        (isBelow ? kStatusLetters : kTitleLetters) * style.metrics(Look::Bold).averageCharWidth();
    int forRight = line.room() - (isAfterStatus ? columns.pillsStart : letters);
    if (progressNumbers > 0) {
        // The bar gives way first, then the other columns.
        const int others = FieldPills::width(all.fields) + columns.numbers.width() + RowLine::kGap;
        // After the bar, and before the column.
        const int beside = progressNumbers + 2 * RowLine::kGap;
        const int spare = forRight - others - beside;
        columns.bar = std::clamp(spare, kLeastColumnBar, kColumnBar);
        // A longer one leaves half of the rest to the titles.
        if (look.wideBars && spare > kColumnBar)
            columns.bar = std::min(kColumnBar + (spare - kColumnBar) / 2, kWideColumnBar);
        columns.progressNumbers = progressNumbers;
        forRight -= columns.progress() + RowLine::kGap;
    }
    columns.numbers.fitInto(forRight - FieldPills::width(all.fields) - RowLine::kGap,
                            all.isContextHigh);
    columns.forPills =
        std::max(line.room() / 3, forRight - columns.numbers.width() - RowLine::kGap);
    columns.pills = FieldPills::fitted(line, all.fields, columns.forPills);
    return columns;
}

int SessionDelegate::statusWidth(const RowLine &line, const Session &session) const
{
    constexpr int kAnyWidth = 100000;
    const SessionLook &look = m_model.look();
    RowDrawing drawing;
    RowLine status = line.elsewhere(drawing, kAnyWidth);
    SessionParts::addStatus(status, session, m_context.asOf(), SessionParts::AgentState::Badge,
                            look.symbols(), SessionParts::isBusy(session),
                            SessionParts::Marks::Both);
    return kAnyWidth - status.room();
}

int SessionDelegate::headWidth(const RowLine &line, const SessionRow &row,
                               const RowStyle &style) const
{
    const Session &session = row.session->session;
    const SessionLook &look = m_model.look();
    int width = statusWidth(line, session) + style.width(titleOf(session), Look::Bold) +
                afterTitle(line, row, {.hasProgressColumn = true}, false, style).width;
    // The bell comes and goes by itself, and must not move anything.
    if (!m_context.noticeOf(session.id))
        width += line.iconSize() + RowLine::kGap;
    if (look.pills == SessionLook::Pills::Left && !row.fields.empty())
        width += FieldPills::width(line, row.fields, m_context.looks()) + RowLine::kGap;
    return width;
}

const SessionDelegate::ProgressColumn &SessionDelegate::progressColumn(int viewWidth,
                                                                       const RowStyle &style) const
{
    const QFont &font = style.font(Look::Small);
    if (m_progressColumn && m_progressColumn->viewWidth == viewWidth &&
        m_progressColumn->font == font)
        return *m_progressColumn;
    ProgressColumn &column = m_progressColumn.emplace();
    column.font = font;
    column.viewWidth = viewWidth;
    const SessionLook &look = m_model.look();
    if (!sessionlines::formOf(look, viewWidth).hasProgressColumn)
        return column;

    const Time now = m_context.asOf();
    std::vector<const SessionRow *> rows; // with something in the column
    int left = 0;
    for (const SessionRow &row : m_model.rows()) {
        if (!row.session)
            continue;
        left = std::max(left, linesLeft(row, style));
        if (sessionlines::progressInColumn(row.session->session, look, now))
            rows.push_back(&row);
    }
    if (rows.empty())
        return column;

    RowDrawing drawing;
    RowLine line(drawing, style, left, viewWidth - kScrollBar - kRight, 0, style.lineHeight());
    if (look.lastActivity)
        line.reserve(ageWidth(style) + RowLine::kGap);
    std::vector<int> heads; // what each needs beside the column, where a title is there
    if (!look.isTitleBelow()) {
        heads.reserve(rows.size());
        for (const SessionRow *row : rows)
            heads.push_back(headWidth(line, *row, style));
    }

    struct Fit {
        int bar = 0;
        QSet<QString> rings;
        int cut = 0;    // the titles that are cut even beside a ring
        int others = 0; // what the other columns have
    };
    const auto fitWith = [&](int numbers) {
        const HeadColumns columns = headColumns(line, numbers, style);
        const int pills = FieldPills::width(columns.pills);
        Fit fit{.bar = columns.bar, .rings = {}, .others = columns.numbers.width() + pills};
        // With the shortest bar.
        int room = line.room() - columns.numbers.width() - columns.progress() - RowLine::kGap +
                   columns.bar - kLeastColumnBar;
        if (look.pills == SessionLook::Pills::Right && !columns.pills.empty())
            room -= pills + RowLine::kGap;
        for (size_t i = 0; i < heads.size(); ++i) {
            const int spare = room - heads[i];
            if (spare >= 0) {
                fit.bar = std::min(fit.bar, kLeastColumnBar + spare);
                continue;
            }
            fit.rings.insert(rows[i]->key);
            if (spare + kLeastColumnBar - SessionParts::kRing < 0)
                ++fit.cut;
        }
        if (!heads.empty() && fit.rings.size() == qsizetype(rows.size()))
            fit.bar = SessionParts::kRing; // no wider for anybody
        return fit;
    };
    const WidestNumbers &numbers = widestNumbers(true, style);
    Fit fit = fitWith(numbers.together);
    column.numbers = numbers.together;
    if (Fit apart = fitWith(numbers.places.width()); apart.rings.size() == fit.rings.size() &&
                                                     apart.cut == fit.cut &&
                                                     apart.others == fit.others) {
        fit = std::move(apart);
        column.numbers = numbers.places.width();
        column.places = numbers.places;
    }
    column.bar = fit.bar;
    column.rings = std::move(fit.rings);
    return column;
}

RowForm SessionDelegate::formOf(int viewWidth, const RowStyle &style) const
{
    RowForm form = sessionlines::formOf(m_model.look(), viewWidth);
    form.hasProgressColumn = form.hasProgressColumn && progressColumn(viewWidth, style).bar > 0;
    return form;
}

QColor colorOfGroup(const SessionRow &group, const GroupColors &colors)
{
    if (const QString chosen = colors.chosen(group.level, group.value); !chosen.isEmpty())
        return QColor(chosen);
    // Those that have a color everywhere keep it here.
    switch (group.level) {
    case GroupLevel::Category:
        return QColor(group.color);
    case GroupLevel::Status:
        if (group.value == kHiddenStatus)
            return colorOf(SessionStatus::Kind::Ended);
        return colorOf(statusKindFromText(group.value).value_or(SessionStatus::Kind::Unknown));
    default:
        return QColor(colors.given(group.level, group.value));
    }
}

std::optional<PillFace> iconOfGroup(const SessionRow &group, const PillLooks &looks)
{
    PillFace face;
    if (group.icon)
        face.chosenIcon = *group.icon;
    else if (isPillLevel(group.level) && !group.value.isEmpty())
        face = FieldPills::faceOf({group.level, group.value}, looks);
    if (iconlibrary::find(face.chosenIcon) || !iconlibrary::imageOf(face.chosenIcon).isNull())
        return face;
    if (group.level != GroupLevel::Agent || group.value.isEmpty() ||
        face.icon == icons::Icon::Agent)
        return std::nullopt;
    return face;
}

QColor SessionDelegate::tintOf(const SessionRow &row) const
{
    const GroupColors &colors = m_context.groupColors();
    if (const QString chosen = colors.chosen(row.level, row.value); !chosen.isEmpty())
        return QColor(chosen);
    const SessionListSettings &settings = m_model.settings();
    if (settings.groupColoring == GroupColoring::One)
        return QColor(settings.groupColor);
    return settings.groupColoring == GroupColoring::Each ? colorOfGroup(row, colors) : QColor();
}

SessionDelegate::Highlight SessionDelegate::highlightOf(const SessionRow &row) const
{
    if (!row.isLatest || m_model.rowsLook().highlight == RowsLook::Highlight::Off)
        return {};
    if (!fadesHighlight())
        return {1, 0ms};
    const auto age = std::chrono::duration_cast<std::chrono::milliseconds>(
        m_context.asOf() - row.session->session.lastEventAt);
    const bool goesOn = m_context.isLive(); // else the time stands still
    if (age < kHighlighted)
        return {1, goesOn ? kHighlighted - age : 0ms};
    if (age >= kHighlighted + kFade || !busymotion::isOn())
        return {};
    return {1 - qreal((age - kHighlighted).count()) / qreal(kFade.count()),
            goesOn ? kFadeStep : 0ms};
}

bool SessionDelegate::isStriped(int row) const
{
    if (m_stripes.empty()) {
        bool isOdd = false;
        for (const SessionRow &one : m_model.rows()) {
            isOdd = !one.isGroup && !isOdd;
            m_stripes.push_back(!one.isGroup && !isOdd);
        }
    }
    return row >= 0 && size_t(row) < m_stripes.size() && m_stripes[size_t(row)];
}

int SessionDelegate::heightOf(const QModelIndex &index, int viewWidth, const RowStyle &style) const
{
    const SessionRow *row = m_model.at(index);
    if (!row)
        return 0;
    if (row->isGroup)
        return style.lineHeight() + 2 * kPadding;
    return sessionHeight(*row, formOf(viewWidth, style), style);
}

int SessionDelegate::pictureSide(const RowStyle &style) const
{
    const SessionLook &look = m_model.look();
    if (look.projectPlace != SessionLook::ProjectPlace::Picture)
        return 0;
    if (!m_hasPictures)
        m_hasPictures = std::ranges::any_of(
            m_model.rows(), [](const SessionRow &row) { return row.projectAtTitle.has_value(); });
    if (!*m_hasPictures)
        return 0;
    return style.lineHeight() + (look.isTitleBelow() ? style.smallLineHeight() : 0);
}

int SessionDelegate::linesLeft(const SessionRow &row, const RowStyle &style) const
{
    const int side = pictureSide(style);
    return rowLeft(row) + (side > 0 ? side + RowLine::kGap : 0);
}

int SessionDelegate::sessionHeight(const SessionRow &row, const RowForm &form,
                                   const RowStyle &style) const
{
    const int own = sessionlines::heightOf(linesOf(row, form), m_model.rowsLook(), style);
    return m_model.look().equalHeights ? std::max(own, equalHeight(form, style)) : own;
}

int SessionDelegate::equalHeight(const RowForm &form, const RowStyle &style) const
{
    const QFont &font = style.font(Look::Small);
    if (!m_equalHeight || m_equalHeight->form != form || m_equalHeight->font != font) {
        int highest = 0;
        for (const SessionRow &row : m_model.rows()) {
            if (row.session)
                highest = std::max(highest, sessionlines::heightForAll(linesOf(row, form),
                                                                       m_model.rowsLook(), style));
        }
        m_equalHeight = {font, form, highest};
    }
    return m_equalHeight->height;
}

const std::vector<SessionLine> &SessionDelegate::linesOf(const SessionRow &row,
                                                         const RowForm &form) const
{
    Lines &known = m_lines[row.key];
    if (known.session != row.session || known.form != form) {
        known = {row.session, form,
                 sessionlines::linesOf(row, m_model.look(), form, m_context.asOf())};
    }
    return known.lines;
}

RowDrawing SessionDelegate::arrange(const QModelIndex &index, int width, int viewWidth,
                                    const RowStyle &style) const
{
    RowDrawing drawing;
    const SessionRow *row = m_model.at(index);
    if (!row)
        return drawing;
    const QColor base = style.palette().color(QPalette::Base);
    const bool isDark = mirante::colors::isDark(style.palette());
    if (row->isGroup) {
        arrangeGroup(drawing, *row, width, style);
        if (const QColor tint = tintOf(*row); tint.isValid()) {
            drawing.fill = mirante::colors::mix(base, tint, isDark ? 0.24 : 0.16);
            drawing.edge = tint;
        }
        return drawing;
    }
    arrangeSession(drawing, *row, width, viewWidth, style);
    if (m_model.rowsLook().stripes && isStriped(index.row()))
        drawing.fill = mirante::colors::mix(base, style.palette().color(QPalette::Text),
                                            rowcolors::stripeShade(isDark));
    if (const Highlight highlight = highlightOf(*row); highlight.strength > 0) {
        const QColor full = mirante::colors::mix(base, kLatest, isDark ? 0.09 : 0.06);
        const QColor without = drawing.fill.isValid() ? drawing.fill : base;
        drawing.fill = mirante::colors::mix(without, full, highlight.strength);
        drawing.lasts = highlight.lasts;
    }
    // Before the others: it is what I look for.
    if (m_model.rowsLook().edges && row->session->session.surelyNeedsMe()) {
        drawing.fill =
            mirante::colors::mix(base, rowcolors::attention, rowcolors::attentionShade(isDark));
        drawing.lasts = 0ms;
    }
    // The bell goes by itself. Without a collector the time stands still.
    if (const Notice *notice = m_context.noticeOf(row->session->session.id);
        notice && m_context.isLive()) {
        const std::chrono::milliseconds left =
            notice->time + NoticeMarks::kShown - m_context.asOf();
        drawing.lasts = drawing.lasts > 0ms ? std::min(drawing.lasts, left) : left;
    }
    return drawing;
}

void SessionDelegate::arrangeGroup(RowDrawing &drawing, const SessionRow &row, int width,
                                   const RowStyle &style) const
{
    drawing.isHeading = true;
    drawing.height = style.lineHeight() + 2 * kPadding;
    RowLine line(drawing, style, kLeft + row.depth * kIndent - 3, width - kRight, kPadding,
                 style.lineHeight());
    const bool isColumn = m_model.settings().isColumn(row.level);
    // That of a closed column points up, as the view turns it: then it is to the right.
    if (RowPart *arrow = line.shape(RowPart::Kind::Arrow, 10, 10))
        arrow->share = !row.isCollapsed ? 1 : isColumn ? -1 : 0;
    addHeading(line, row, width, style);
}

SessionDelegate::Tab SessionDelegate::arrangeTab(const QModelIndex &index,
                                                 const RowStyle &style) const
{
    constexpr int kAnyWidth = 100000;
    Tab tab;
    const SessionRow *row = m_model.at(index);
    if (!row || !row->isGroup)
        return tab;
    tab.drawing.isHeading = true;
    tab.drawing.height = style.lineHeight() + 2 * kPadding;
    tab.drawing.edge = tintOf(*row);
    RowLine line(tab.drawing, style, kTabPadding, kAnyWidth, kPadding, style.lineHeight());
    addHeading(line, *row, kWidestTabName, style);
    tab.width = kAnyWidth - line.room() - RowLine::kGap + kTabPadding;
    return tab;
}

void SessionDelegate::addHeading(RowLine &line, const SessionRow &row, int widestName,
                                 const RowStyle &style) const
{
    if (!row.color.isEmpty())
        line.dot(QColor(row.color));
    if (row.icon) {
        if (RowPart *icon = line.icon(icons::Icon::Level, Look::Dim))
            icon->chosenIcon = *row.icon;
    }
    if (m_model.settings().groupIcons && isPillLevel(row.level) && !row.value.isEmpty()) {
        const PillFace face = FieldPills::faceOf({row.level, row.value}, m_context.looks());
        if (RowPart *icon = line.icon(face.icon, Look::Dim)) {
            icon->chosenIcon = face.chosenIcon;
            icon->color = face.color;
        }
    }
    if (row.isPinned) {
        if (RowPart *pin = line.icon(icons::Icon::Pin, Look::Dim))
            pin->toolTip =
                m_model.settings().isColumn(row.level) || m_model.settings().isTab(row.level)
                    ? tr("Pinned to the left")
                    : tr("Pinned to the top");
    }
    // The counts matter more than the end of a long name.
    const QString count = QString::number(row.count);
    int needed = style.width(count, Look::Dim) + RowLine::kGap;
    const QString waiting = row.needsInput > 0 ? texts::needInput(row.needsInput) : QString();
    const QString stuck = row.stuck > 0 ? texts::possiblyStuck(row.stuck) : QString();
    const bool isSure = row.surelyNeedsMe > 0; // or all of them are guesses
    if (!waiting.isEmpty()) {
        needed += (isSure ? line.solidBadgeWidth(waiting) : line.badgeWidth(waiting)) +
                  RowLine::kGap;
    }
    if (!stuck.isEmpty())
        needed += line.badgeWidth(stuck) + RowLine::kGap;
    const int most = std::max(line.room() / 2, line.room() - needed);
    if (RowPart *label = line.text(row.label, Look::Strong, std::min(most, widestName)))
        label->toolTip = row.fullLabel();
    line.text(count, Look::Dim);
    if (isSure)
        line.solidBadge(waiting, rowcolors::urgent);
    else if (!waiting.isEmpty())
        line.badge(waiting, rowcolors::attention);
    if (!stuck.isEmpty())
        line.badge(stuck, rowcolors::neutral);
}

void SessionDelegate::arrangeSession(RowDrawing &drawing, const SessionRow &row, int width,
                                     int viewWidth, const RowStyle &style) const
{
    const RowForm form = formOf(viewWidth, style);
    const Session &session = row.session->session;
    const bool isDimmed = session.attention && session.attention->dimmed;
    drawing.isFaded = isDimmed || session.stale || session.state == SessionState::Ended;
    // One that is set aside, or left out by its level, has no edge of its own: it is not to stand
    // out. Nor does a pull request, of one that is dimmed.
    const bool needsMe = !session.isLeftOut();
    if (!m_model.rowsLook().edges)
        drawing.edge = QColor(); // the badges say it too
    else if ((session.state == SessionState::Error && needsMe) ||
             (SessionParts::isBlocked(session) && !session.isApart()))
        drawing.edge = rowcolors::bad;
    else if (session.state == SessionState::NeedsInput && needsMe)
        drawing.edge = session.mayNeedInput() ? rowcolors::guess : rowcolors::attention;

    drawing.height = sessionHeight(row, form, style); // the lines start at the top of it
    const std::vector<SessionLine> &lines = linesOf(row, form);
    int top = sessionlines::paddingOf(m_model.rowsLook());
    const int left = linesLeft(row, style);
    if (const int side = pictureSide(style); side > 0 && row.projectAtTitle) {
        RowLine picture(drawing, style, rowLeft(row), rowLeft(row) + side, top, side);
        FieldPills::addPicture(picture, *row.projectAtTitle, m_context.looks(), side);
    }
    // A narrow list has no room to spare: there the lines below the picture start under it.
    const size_t besidePicture = !form.isNarrow                    ? lines.size()
                                 : m_model.look().isTitleBelow() ? 2
                                                                 : 1;
    const auto next = [&](size_t i) {
        const int height = sessionlines::heightOf(lines[i], style);
        RowLine place(drawing, style, i < besidePicture ? left : rowLeft(row), width - kRight, top,
                      height);
        top += height;
        return place;
    };
    // The first two can share what they show, so they are arranged together.
    const bool hasSecond = lines.size() > 1 && (lines[1].kind == SessionLine::Kind::Title ||
                                                lines[1].kind == SessionLine::Kind::Details);
    const RowLine first = next(0);
    arrangeHead(first, hasSecond ? std::optional(next(1)) : std::nullopt, lines[0].kind, row,
                width, viewWidth, form, style);
    for (size_t i = hasSecond ? 2 : 1; i < lines.size(); ++i)
        arrangeLine(next(i), lines[i], row, style);
    if (!m_context.isLive())
        SessionParts::stopChecks(drawing);
}

void SessionDelegate::arrangeHead(RowLine line, std::optional<RowLine> second,
                                  SessionLine::Kind first, const SessionRow &row, int width,
                                  int viewWidth, const RowForm &form, const RowStyle &style) const
{
    const bool isNarrow = form.isNarrow;
    const KnownSession &known = *row.session;
    const Session &session = known.session;
    const Time now = m_context.asOf();
    const bool isBusy = m_context.isLive() && SessionParts::isBusy(session);
    const SessionLook &look = m_model.look();
    const SessionParts::RepoLook repos(look);
    const bool isBelow = first == SessionLine::Kind::Status;
    const bool hasDetails = isNarrow && (isBelow || second); // on another line than the title
    const bool isPillsLeft = look.pills == SessionLook::Pills::Left;

    if (look.lastActivity) {
        if (RowPart *age =
                line.column(texts::age(session.lastEventAt, now), Look::SmallDim, ageWidth(style)))
            age->toolTip =
                tr("Last activity: %1").arg(texts::fullMoment(session.lastEventAt)) +
                (highlightOf(row).strength > 0 ? u'\n' + tr("The last one that was active here")
                                               : QString());
    }

    // Working time and the context, at the right of the first line, or of the second. Those that
    // the list hides leave no gap.
    NumberColumns columns{kPieSize, style.width(u"999k"_s, Look::SmallDim),
                          style.width(u"23 h 59 min"_s, Look::SmallDim)};
    using Context = SessionLook::Context;
    const bool isHigh = SessionParts::isContextHigh(session);
    if (look.context == Context::Hidden || (look.context == Context::From80 && !isHigh))
        columns.count = columns.meter = 0;
    if (!look.workingTime)
        columns.worked = 0;
    // Those of a wide list are the same in every row.
    const ProgressColumn none;
    const ProgressColumn &progressPlace = isNarrow ? none : progressColumn(viewWidth, style);
    const int progressBar = progressPlace.bar;
    HeadColumns shared;
    if (!isNarrow) {
        shared = headColumns(line, progressBar > 0 ? progressPlace.numbers : 0, style);
        columns = shared.numbers;
    }
    const bool hasContext = session.tokens && session.tokens->context > 0;
    const bool hasWindow = hasContext && session.tokens->window > 0;
    const auto numbers = [&](RowLine &into) {
        const WorkTimes times = timesAt(known, now);
        if (RowPart *worked =
                into.column(texts::duration(times.worked), Look::SmallDim, columns.worked))
            worked->toolTip = SessionParts::timesToolTip(times);
        // Where a number never comes, a dash says so: an empty place looks like none yet.
        const auto missing = [&](const QString &why, int columnWidth) {
            RowPart *part = into.column(why.isEmpty() ? QString() : QStringLiteral(u"\u2013"),
                                        Look::SmallFaint, columnWidth);
            if (part)
                part->toolTip = why;
        };
        if (look.context == Context::From80 && !isHigh) {
            missing({}, columns.count);
            missing({}, columns.meter);
            return;
        }
        if (!hasContext) {
            missing(SessionParts::noTokens(session), columns.count);
            missing({}, columns.meter);
            return;
        }
        const Tokens &tokens = *session.tokens;
        const QString toolTip = SessionParts::tokensToolTip(session, now);
        const QColor color = SessionParts::contextColor(tokens);
        if (RowPart *count = into.column(hasWindow ? texts::percent(tokens.context, tokens.window)
                                                   : texts::count(tokens.context),
                                         Look::SmallDim, columns.count)) {
            count->toolTip = toolTip;
            if (color != rowcolors::neutral)
                count->color = color;
        }
        if (!hasWindow) {
            missing(SessionParts::noWindow(session), columns.meter);
            return;
        }
        if (RowPart *meter = into.columnShape(RowPart::Kind::Pie, columns.meter, columns.meter)) {
            meter->toolTip = toolTip;
            meter->color = color;
            meter->share = std::clamp(qreal(tokens.context) / qreal(tokens.window), 0.0, 1.0);
        }
    };
    // The pills that follow the status start at one place in all rows.
    const bool isAfterStatus = isBelow && isPillsLeft && width >= kTiny;
    const int start = !isAfterStatus ? 0
                      : isNarrow     ? pillsStart(true, line.room(), style)
                                     : shared.pillsStart;
    // How far it is, in a column of its own. One that stopped before its list was done has that
    // there too, and not beside its title.
    const auto progress = sessionlines::progressOf(session, look, now);
    const bool hasNumbers = progress && SessionParts::hasProgressNumbers(*progress);
    const auto unfinished = form.hasProgressColumn && !hasNumbers
                                ? SessionParts::unfinishedTag(session, now)
                                : std::nullopt;
    int besideTitle = 0; // the pills that follow the title
    if (!isNarrow) {
        numbers(line);
        if (!isPillsLeft)
            FieldPills::addInColumns(line, row.fields, shared.pills, m_context.looks());
        else if (!isBelow)
            besideTitle =
                std::min(FieldPills::width(line, row.fields, m_context.looks()), shared.forPills);
        // The title of a row with nothing there has the room of the column.
        const auto shown = form.hasProgressColumn
                               ? sessionlines::progressInColumn(session, look, now)
                               : std::nullopt;
        if (shown) {
            const bool isRing = progressPlace.rings.contains(row.key);
            shared.bar = isRing ? SessionParts::kRing : progressBar;
            RowLine place = line.takeEnd(shared.progress());
            SessionParts::addProgress(place, session, *shown, now,
                                      {.isBusy = isBusy,
                                       .showsStep = false,
                                       .barWidth = progressBar,
                                       .isColumn = true,
                                       .isRing = isRing,
                                       .toolTip = unfinished ? unfinished->toolTip : QString(),
                                       .numbers = progressPlace.places});
        }
    } else if (!hasDetails) {
        columns.fitInto(line.room() / 2, isHigh);
        numbers(line);
    }

    using Marks = SessionParts::Marks;
    const bool isTiny = width < kTiny;
    const bool isStatusSplit = look.isStatusSplit() && !isTiny; // a tiny one has no label
    const auto addMarks = [&](RowLine &into, Marks marks) {
        SessionParts::addStatus(into, session, now,
                                isNarrow ? SessionParts::AgentState::Dot
                                         : SessionParts::AgentState::Badge,
                                look.symbols(), isBusy, marks);
    };
    const int beforeStatus = line.room();
    if (isStatusSplit)
        addMarks(line, Marks::Status);
    else if (!isTiny)
        addMarks(line, Marks::Both);
    else {
        const QColor color = SessionParts::statusColor(session);
        const Symbol symbol = SessionParts::statusSymbol(session);
        if (RowPart *dot =
                isBusy && symbol == Symbol::Circle ? line.busy(color) : line.dot(color, symbol))
            dot->toolTip = SessionParts::statusToolTip(session, now);
    }

    if (isAfterStatus)
        line.skip(std::max(0, start - (beforeStatus - line.room())));
    if (isAfterStatus && !isNarrow) {
        FieldPills::addInColumns(line, row.fields, shared.pills, m_context.looks(), look.pills);
    }

    RowLine titled = isBelow ? *second : line;
    if (isStatusSplit)
        addMarks(titled, Marks::State);
    if (besideTitle > 0)
        titled.reserve(besideTitle + RowLine::kGap);
    // The title gives way to what stands after it, as far as a third of the room.
    AfterTitle after = afterTitle(titled, row, form, hasDetails, style);
    std::vector<SessionParts::Tag> &tags = after.tags;
    int needed = after.width;
    // Beside the pills, the room of what finds no place would be a hole: the title takes it.
    while (besideTitle > 0 && !tags.empty() && titled.room() - needed < titled.room() / 3) {
        needed -= titled.badgeWidth(tags.back().text) + RowLine::kGap;
        tags.pop_back();
    }
    const QString title = titleOf(session);
    // Nothing else in the row of a session is as bold, so that it is found at a glance.
    if (RowPart *text =
            titled.text(title, Look::Bold, std::max(titled.room() / 3, titled.room() - needed)))
        text->toolTip = title;
    if (after.project > 0)
        FieldPills::addPlain(titled, *row.projectAtTitle, m_context.looks());
    // Before all that can be left out, so that it always has room.
    if (session.isUnseen()) {
        if (RowPart *badge = titled.solidBadge(texts::newBadge(), rowcolors::news))
            badge->toolTip = texts::unseen(session.unseenSince, now);
    }
    if (const Notice *notice = m_context.noticeOf(session.id))
        SessionParts::addNotice(titled, *notice);
    SessionParts::addAttention(titled, session, m_context.attention(), now);
    for (const SessionParts::Tag &tag : tags)
        SessionParts::addTag(titled, tag);
    if (after.pulls > 0)
        SessionParts::addPulls(titled, session, repos, now);
    if (besideTitle > 0) {
        titled.reserve(-besideTitle - RowLine::kGap);
        FieldPills::add(titled, row.fields, m_context.looks());
    }

    if (hasDetails) {
        const bool showsCategory = row.showsCategoryBadge();
        RowLine details = isBelow ? line : *second;
        // The numbers are for what the rest leaves. Here a missing one needs no place.
        if (!hasContext)
            columns.count = 0;
        if (!hasWindow)
            columns.meter = 0;
        int others = FieldPills::width(details, row.fields, m_context.looks());
        if (showsCategory)
            others += details.badgeWidth(session.category.name) + RowLine::kGap;
        if (sessionlines::hasPullsBeside(look))
            others += SessionParts::pullsWidth(session, repos, now, style);
        columns.fitInto(details.room() - others, isHigh);
        numbers(details);
        // Those that start at one place come before what has another width in each row.
        const int rest = others - FieldPills::width(details, row.fields, m_context.looks());
        if (isAfterStatus) {
            details.reserve(rest);
            FieldPills::add(details, row.fields, m_context.looks());
            details.reserve(-rest);
            if (!row.fields.empty())
                details.skip(RowLine::kGap / 2);
        }
        if (showsCategory)
            SessionParts::addTag(details, SessionParts::categoryTag(session.category));
        if (sessionlines::hasPullsBeside(look))
            SessionParts::addPulls(details, session, repos, now);
        // At the right each row is for itself, as each has other numbers after them.
        if (!isAfterStatus)
            FieldPills::add(details, row.fields, m_context.looks(), look.pills);
    }
}

SessionDelegate::AfterTitle SessionDelegate::afterTitle(const RowLine &line, const SessionRow &row,
                                                        const RowForm &form, bool hasDetails,
                                                        const RowStyle &style) const
{
    using Progress = SessionLook::Progress;
    const Session &session = row.session->session;
    const SessionLook &look = m_model.look();
    const Time now = m_context.asOf();
    AfterTitle after{.tags = SessionParts::tagsOf(session)};
    // Where the pull requests are beside the title too, their chips say that they are merged. None
    // says that one is ready.
    const SessionParts::RepoLook repos(look);
    const bool hasPullsBeside = sessionlines::hasPullsBeside(look);
    const bool isSaidBeside = workBadge(session) == WorkStatus::Kind::Merged && hasPullsBeside &&
                              SessionParts::hasPulls(session, repos, now);
    if (auto work = SessionParts::workTag(session); work && !isSaidBeside)
        after.tags.push_back(*std::move(work));
    // In a column of its own it is not here too, nor when its line has the same count, as from a
    // report that is older than the list.
    const auto onLine = sessionlines::progressOf(session, look, now);
    const bool isSaidBelow =
        form.hasProgressColumn || (onLine && onLine->hasCountOf(session.tasks));
    const auto count =
        look.hasProgressLine()
            ? (isSaidBelow ? std::nullopt : SessionParts::unfinishedTag(session, now))
        : look.progress == Progress::Count ? SessionParts::progressTag(session, now)
                                           : std::nullopt;
    if (count)
        after.tags.push_back(*count);
    if (row.showsCategoryBadge() && !hasDetails)
        after.tags.push_back(SessionParts::categoryTag(session.category));

    after.width = SessionParts::attentionWidth(line, session);
    if (row.projectAtTitle && look.projectPlace == SessionLook::ProjectPlace::AfterTitle) {
        after.project = FieldPills::plainWidth(line, *row.projectAtTitle, m_context.looks());
        after.width += after.project + RowLine::kGap;
    }
    if (session.isUnseen())
        after.width += line.solidBadgeWidth(texts::newBadge()) + RowLine::kGap;
    if (m_context.noticeOf(session.id))
        after.width += line.iconSize() + RowLine::kGap;
    for (const SessionParts::Tag &tag : after.tags)
        after.width += line.badgeWidth(tag.text) + RowLine::kGap;
    if (!form.isNarrow && hasPullsBeside)
        after.pulls = SessionParts::pullsWidth(session, repos, now, style);
    after.width += after.pulls;
    return after;
}

// Those that say what happens have an icon first, in one column, as their texts are of the same
// size and as dim.
void SessionDelegate::arrangeLine(RowLine line, const SessionLine &what, const SessionRow &row,
                                  const RowStyle &style) const
{
    const Session &session = row.session->session;
    const Time now = m_context.asOf();
    switch (what.kind) {
    case SessionLine::Kind::Question: {
        const int side = style.metrics(Look::Small).height();
        // One that can wait, or that does not count, does not stand out.
        const bool canWait = session.asksMeanwhile();
        const bool isQuiet = canWait || session.isLeftOut();
        if (RowPart *mark = line.shape(RowPart::Kind::Question, side, side))
            mark->color = isQuiet ? rowcolors::neutral : rowcolors::attention;
        if (RowPart *text = line.text(SessionParts::askedLine(*session.needs),
                                      isQuiet ? Look::SmallDim : Look::Small)) {
            text->toolTip = SessionParts::askedInFull(*session.needs);
            if (canWait)
                text->toolTip += "\n\n"_L1 + SessionParts::whyItCanWait();
            else if (!isQuiet)
                text->color = rowcolors::attention;
        }
        // The question goes first, so they get only the room that it leaves.
        const QStringList &options = session.needs->options;
        if (!options.isEmpty() && line.room() > kLeastOptions) {
            if (RowPart *text = line.text(options.join(u" · "_s), Look::SmallDim))
                text->toolTip = SessionParts::askedInFull(*session.needs);
        }
        break;
    }
    case SessionLine::Kind::Failure: {
        const QString why = SessionParts::failureLine(session, now);
        const bool isQuiet = session.isLeftOut();
        const int side = style.metrics(Look::Small).height();
        if (RowPart *mark = line.shape(RowPart::Kind::Failure, side, side))
            mark->color = isQuiet ? rowcolors::neutral : rowcolors::bad;
        if (RowPart *text = line.text(why, isQuiet ? Look::SmallDim : Look::Small)) {
            text->toolTip = why;
            if (!isQuiet)
                text->color = rowcolors::bad;
        }
        break;
    }
    case SessionLine::Kind::Progress:
        if (const auto progress = sessionlines::progressOf(session, m_model.look(), now)) {
            const bool showsStep = m_model.look().showsStep();
            const int room = line.room() - line.iconSize() - RowLine::kGap; // the icon comes first
            // Before a step the numbers follow each other, as it needs the room more.
            const WidestNumbers &numbers = widestNumbers(false, style);
            const bool areApart =
                !showsStep &&
                numbers.places.width() + RowLine::kGap + SessionParts::kLeastBar <= room;
            const auto places = areApart ? numbers.places : SessionParts::ProgressNumbers{};
            SessionParts::addProgress(
                line, session, *progress, now,
                {.isBusy = m_context.isLive() && SessionParts::isBusy(session),
                 .showsStep = showsStep,
                 .barWidth = progressBarWidth(room, areApart ? places.width() : numbers.together),
                 .numbers = places});
        }
        break;
    case SessionLine::Kind::Step:
        if (const auto progress = sessionlines::progressOf(session, m_model.look(), now))
            SessionParts::addProgressStep(line, session, *progress, now);
        break;
    case SessionLine::Kind::Note: {
        const QString toolTip = SessionParts::attentionToolTip(session, m_context.attention(), now);
        const QString age = texts::age(session.attention->since, now);
        const int beside = style.width(age, Look::SmallFaint) + RowLine::kGap;
        line.icon(icons::Icon::Note, Look::SmallFaint);
        if (RowPart *text = line.text(session.attention->note.simplified(), Look::SmallDim,
                                      line.room() - beside))
            text->toolTip = toolTip;
        if (RowPart *text = line.text(age, Look::SmallFaint))
            text->toolTip = toolTip;
        break;
    }
    case SessionLine::Kind::Summary: {
        const bool isOld = session.isSummaryOutdated();
        const QString age = texts::age(session.summaryAt, now);
        const QString manual =
            session.summarySource == SummarySource::Manual ? tr("manual") : QString();
        int beside = style.width(age, Look::SmallFaint) + RowLine::kGap;
        if (!manual.isEmpty())
            beside += line.badgeWidth(manual) + RowLine::kGap;
        line.icon(icons::Icon::Summary, Look::SmallFaint);
        if (RowPart *text =
                line.text(session.summary.simplified(), isOld ? Look::SmallFaint : Look::SmallDim,
                          line.room() - beside)) {
            text->toolTip = session.summary;
            if (isOld)
                text->toolTip += "\n\n"_L1 + tr("It was asked something else since.");
            if (const QString next = SessionParts::nextSummary(session, now); !next.isEmpty())
                text->toolTip += "\n\n"_L1 + next;
        }
        if (RowPart *text = line.text(age, Look::SmallFaint))
            text->toolTip = tr("Summary of %1").arg(texts::fullMoment(session.summaryAt));
        if (!manual.isEmpty()) {
            if (RowPart *badge = line.badge(manual, rowcolors::neutral))
                badge->toolTip = tr("This summary was asked for");
        }
        break;
    }
    case SessionLine::Kind::Pulls:
        line.icon(icons::Icon::Pulls, Look::SmallFaint);
        SessionParts::addPullsSummary(line, session, now);
        break;
    case SessionLine::Kind::Repository:
        line.icon(icons::Icon::Branch, Look::SmallFaint);
        SessionParts::addRepoLine(line, session, SessionParts::RepoLook(m_model.look()), what.index,
                                  now, what.rest);
        break;
    case SessionLine::Kind::Head:
    case SessionLine::Kind::Status:
    case SessionLine::Kind::Title:
    case SessionLine::Kind::Details:
        break; // arrangeHead()
    }
}

} // namespace highraven
