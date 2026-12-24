#include "ui/rows/UsageDelegate.h"

#include "ui/data/Texts.h"

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kPadding = 4;
constexpr int kLeft = 10;
constexpr int kIndent = 8;
constexpr int kMeterHeight = 6;
constexpr int kLeastMeter = 48;
constexpr int kMostMeter = 240;
// In percent. The number is bold from the first on, so that the colour says nothing alone.
constexpr int kNearlyFull = 80;
constexpr int kFull = 95;

QColor colourOf(int used)
{
    return used >= kFull         ? rowcolours::bad
           : used >= kNearlyFull ? rowcolours::attention
                                 : rowcolours::busy;
}

QString readToolTip(const UsageRow &row)
{
    return UsageDelegate::tr("Read %1 by %2").arg(texts::fullMoment(row.takenAt), row.machine);
}

} // namespace

UsageDelegate::UsageDelegate(const UsageModel &model, QObject *parent)
    : RowDelegate(parent), m_model(model)
{
}

int UsageDelegate::heightOf(const QModelIndex &index, int /*viewWidth*/,
                            const RowStyle &style) const
{
    return m_model.at(index) ? 2 * kPadding + style.lineHeight() : 0;
}

RowDrawing UsageDelegate::arrange(const QModelIndex &index, int width, int viewWidth,
                                  const RowStyle &style) const
{
    RowDrawing drawing;
    const UsageRow *row = m_model.at(index);
    if (!row)
        return drawing;
    drawing.height = heightOf(index, viewWidth, style);
    const int right = width - kLeft;
    if (row->kind == UsageRow::Kind::Account) {
        arrangeAccount(drawing, *row, right, style);
        return drawing;
    }
    drawing.hasLine = row->isLast;
    drawing.isFaded = row->isOld;
    if (row->kind == UsageRow::Kind::Limit) {
        arrangeLimit(drawing, *row, right, style);
        return drawing;
    }
    RowLine line(drawing, style, kLeft + kIndent, right, kPadding, style.lineHeight());
    const QString trouble = texts::usageTrouble(row->trouble, row->agent);
    if (RowPart *text = line.text(trouble, Look::Dim))
        text->toolTip = trouble + u'\n' + readToolTip(*row);
    return drawing;
}

void UsageDelegate::arrangeAccount(RowDrawing &drawing, const UsageRow &row, int right,
                                   const RowStyle &style) const
{
    drawing.isHeading = true;
    RowLine line(drawing, style, kLeft, right, kPadding, style.lineHeight());
    const Time now = currentTime();
    const QString title = row.title();
    const QString read = texts::readAgo(row.takenAt, now);
    const QString sessions = row.sessions == 1 ? tr("1 session")
                                               : tr("%1 sessions").arg(row.sessions);
    // Where there is little room, the name goes before the longer forms of what stands at the end,
    // but never before the bare age: nobody shall take an old number for a new one.
    const QString bareAge = texts::age(row.takenAt, now);
    const int forTitle = line.iconSize() + RowLine::kGap +
                         std::min(style.width(title, Look::Strong), line.room() / 2) +
                         2 * RowLine::kGap;
    for (const QString &end : {sessions + QStringLiteral(" \u00B7 ") + read, read, bareAge}) {
        const int width = style.width(end, Look::SmallDim);
        if (forTitle + width > line.room() && end != bareAge)
            continue;
        if (RowPart *text = line.column(end, Look::SmallDim, width))
            text->toolTip = readToolTip(row);
        break;
    }
    QStringList about{title, texts::agent(row.agent)};
    if (!row.name.isEmpty() && !row.place.isEmpty())
        about << row.place;
    about << sessions << readToolTip(row);
    const QString toolTip = about.join(u'\n');
    if (RowPart *icon = line.icon(icons::forAgent(row.agent), Look::Dim))
        icon->toolTip = texts::agent(row.agent);
    if (RowPart *text = line.text(title, Look::Strong))
        text->toolTip = toolTip;
    if (RowPart *text = line.text(texts::agent(row.agent), Look::SmallDim))
        text->toolTip = toolTip;
}

void UsageDelegate::arrangeLimit(RowDrawing &drawing, const UsageRow &row, int right,
                                 const RowStyle &style) const
{
    const Time now = currentTime();
    const int left = kLeft + kIndent;
    // By all the lines, so that every one has the same columns.
    int nameWidth = 0;
    int longWidth = 0;
    int shortWidth = 0;
    for (const UsageRow &one : m_model.rows()) {
        if (one.kind != UsageRow::Kind::Limit)
            continue;
        nameWidth =
            std::max(nameWidth, style.width(texts::usageLimit(one.limit), Look::Plain));
        if (one.shown != UsageLimit::Shown::Used || !isSet(one.limit.resetsAt))
            continue;
        longWidth = std::max(
            longWidth, style.width(texts::startsAgain(one.limit.resetsAt, now), Look::SmallDim));
        shortWidth = std::max(
            shortWidth, style.width(texts::momentAhead(one.limit.resetsAt, now), Look::SmallDim));
    }
    nameWidth = std::min(nameWidth, (right - left) * 2 / 5);

    const QString name = texts::usageLimit(row.limit);
    const QString toolTip = name + u": "_s + texts::usageOf(row.limit, now) +
                            (isSet(row.limit.resetsAt)
                                 ? u" ("_s + texts::fullMoment(row.limit.resetsAt) + u')'
                                 : QString()) +
                            u'\n' + readToolTip(row);
    const int height = style.lineHeight();
    RowLine names(drawing, style, left, left + nameWidth, kPadding, height);
    if (RowPart *text = names.text(name, Look::Plain))
        text->toolTip = toolTip;
    int at = left + nameWidth + 2 * RowLine::kGap;

    if (row.shown != UsageLimit::Shown::Used) {
        RowLine words(drawing, style, at, right, kPadding, height);
        if (RowPart *text = words.text(texts::usageOf(row.limit, now), Look::SmallDim))
            text->toolTip = toolTip;
        return;
    }
    const int share = *row.limit.used;
    const int shareWidth = style.width(u"100%"_s, Look::Strong);
    const auto fits = [&](int timeWidth) {
        return at + kLeastMeter + shareWidth + 3 * RowLine::kGap + timeWidth <= right;
    };
    const bool isLong = fits(longWidth);
    const int timeWidth = isLong ? longWidth : fits(shortWidth) ? shortWidth : 0;
    const int forTime = timeWidth > 0 ? timeWidth + 2 * RowLine::kGap : 0;
    const int meterWidth =
        std::min(kMostMeter, right - at - RowLine::kGap - shareWidth - forTime);
    if (meterWidth >= kLeastMeter / 2) {
        RowLine bar(drawing, style, at, at + meterWidth, kPadding, height);
        if (RowPart *meter = bar.shape(RowPart::Kind::Meter, meterWidth, kMeterHeight)) {
            meter->share = share / 100.0;
            meter->colour = colourOf(share);
            meter->toolTip = toolTip;
        }
        at += meterWidth + RowLine::kGap;
    }
    RowLine shares(drawing, style, at, at + shareWidth, kPadding, height);
    if (RowPart *text = shares.column(u"%1%"_s.arg(share),
                                      share >= kNearlyFull ? Look::Strong : Look::Plain,
                                      shareWidth)) {
        text->toolTip = toolTip;
        if (share >= kNearlyFull)
            text->colour = colourOf(share);
    }
    if (timeWidth == 0 || !isSet(row.limit.resetsAt))
        return;
    at += shareWidth + 2 * RowLine::kGap;
    RowLine times(drawing, style, at, right, kPadding, height);
    if (RowPart *text = times.text(isLong ? texts::startsAgain(row.limit.resetsAt, now)
                                          : texts::momentAhead(row.limit.resetsAt, now),
                                   Look::SmallDim))
        text->toolTip = toolTip;
}

} // namespace highraven
