#include "ui/rows/ComputersDelegate.h"

#include "ui/data/Texts.h"
#include "ui/rows/ShareMeter.h"

#include <algorithm>
#include <chrono>
#include <optional>
#include <utility>
#include <vector>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kPadding = 4;
constexpr int kLeft = 10;
constexpr int kIndent = 8;
constexpr int kColumnGap = 2 * RowLine::kGap;
constexpr int kChartLines = 2; // how high a chart is that is not small
constexpr int kMostChartWidth = 480;

// By the height of the text, as heightOf() measures none.
bool isWide(int viewWidth, const RowStyle &style)
{
    return viewWidth >= 30 * style.lineHeight();
}

// The lines of one share in the hour that ends at `end`. They stop where the computer told nothing.
std::vector<std::vector<QPointF>> runsOf(const QList<LoadReading> &history,
                                         std::optional<int> LoadReading::*share, Time end)
{
    using Part = std::chrono::duration<qreal>;
    std::vector<std::vector<QPointF>> runs;
    Time before{};
    bool isGoingOn = false;
    for (const LoadReading &reading : history) {
        const std::optional<int> value = reading.*share;
        const qreal at = 1 - Part(end - reading.takenAt) / Part(MachineLoad::kHistory);
        if (!value || at < 0) {
            isGoingOn = false;
            continue;
        }
        if (!isGoingOn || reading.takenAt - before > MachineLoad::kOld)
            runs.emplace_back();
        runs.back().emplace_back(at, *value / 100.0);
        before = reading.takenAt;
        isGoingOn = true;
    }
    return runs;
}

QString toolTipOf(const ComputerRow &row, bool hasCharts)
{
    const MachineLoad &load = row.load;
    QStringList lines{load.machine, u"%1: %2"_s.arg(texts::cpu(), texts::share(load.cpu)),
                      u"%1: %2"_s.arg(texts::memory(), texts::share(load.memory)),
                      ComputersDelegate::tr("Read %1").arg(texts::fullMoment(load.takenAt))};
    if (hasCharts)
        lines << ComputersDelegate::tr("The charts show the last hour, from 0% to 100%.");
    if (row.isOld)
        lines << ComputersDelegate::tr("It has sent nothing since.");
    return lines.join(u'\n');
}

// Both shares, between these edges, with charts of the hour that ends at `chartsEnd`, or else with
// bars. Every row has the same columns, as nothing here depends on it.
void arrangeShares(RowDrawing &drawing, const MachineLoad &load, int left, int right, int top,
                   int height, const std::optional<Time> &chartsEnd, const RowStyle &style)
{
    const int number = sharemeter::numberWidth(style);
    const QString cpu = texts::cpu();
    QString memory = texts::memory();
    const auto withoutBars = [&] {
        return style.width(cpu, Look::Dim) + style.width(memory, Look::Dim) + 2 * number +
               2 * RowLine::kGap + kColumnGap;
    };
    if (withoutBars() > right - left)
        memory = texts::shortMemory();
    int bar = std::min(chartsEnd ? kMostChartWidth : sharemeter::kMostWidth,
                       (right - left - withoutBars()) / 2 - RowLine::kGap);
    if (bar < sharemeter::kLeastWidth / 2)
        bar = 0;

    int at = left;
    const auto add = [&](const QString &name, const std::optional<int> &share,
                         std::optional<int> LoadReading::*inHistory) {
        const int nameWidth = style.width(name, Look::Dim);
        const int forShare = (bar > 0 ? bar + RowLine::kGap : 0) + number;
        RowLine names(drawing, style, at, std::min(right, at + nameWidth), top, height);
        names.text(name, Look::Dim);
        at += nameWidth + RowLine::kGap;
        RowLine line(drawing, style, at, std::min(right, at + forShare), top, height);
        if (!share) {
            // Cut short, the word would say nothing. The tooltip has it.
            const QString unknown = texts::share(share);
            line.text(style.width(unknown, Look::SmallDim) <= forShare ? unknown : u"?"_s,
                      Look::SmallDim);
        } else {
            if (bar > 0 && chartsEnd) {
                if (RowPart *chart = line.shape(RowPart::Kind::Chart, bar, height)) {
                    chart->color = sharemeter::colorOf(*share);
                    chart->runs = runsOf(load.history, inHistory, *chartsEnd);
                }
            } else if (bar > 0) {
                sharemeter::placeBar(line, *share, bar);
            }
            sharemeter::placeNumber(line, *share, style);
        }
        at += forShare + kColumnGap;
    };
    add(cpu, load.cpu, &LoadReading::cpu);
    add(memory, load.memory, &LoadReading::memory);
}

} // namespace

ComputersDelegate::ComputersDelegate(const ComputersModel &model, QObject *parent)
    : RowDelegate(parent), m_model(model)
{
}

// Else they would be too small to read. By the height of the text too.
bool ComputersDelegate::hasCharts(int viewWidth, const RowStyle &style) const
{
    return m_view != ComputersView::Bars && viewWidth >= 20 * style.lineHeight();
}

int ComputersDelegate::linesOfShares(int viewWidth, const RowStyle &style) const
{
    return m_view == ComputersView::History && hasCharts(viewWidth, style) ? kChartLines : 1;
}

int ComputersDelegate::heightOf(const QModelIndex &index, int viewWidth,
                                const RowStyle &style) const
{
    const int lines = linesOfShares(viewWidth, style) + (isWide(viewWidth, style) ? 0 : 1);
    return m_model.at(index) ? 2 * kPadding + lines * style.lineHeight() : 0;
}

RowDrawing ComputersDelegate::arrange(const QModelIndex &index, int width, int viewWidth,
                                      const RowStyle &style) const
{
    RowDrawing drawing;
    const ComputerRow *row = m_model.at(index);
    if (!row)
        return drawing;
    drawing.height = heightOf(index, viewWidth, style);
    drawing.isFaded = row->isOld;
    const int right = width - kLeft;
    const bool charts = hasCharts(viewWidth, style);
    const int shares = linesOfShares(viewWidth, style) * style.lineHeight();
    const int height = isWide(viewWidth, style) ? shares : style.lineHeight();
    // By all the rows, so that every one has the same columns.
    const Time now = currentTime();
    Time end = now; // the clock of the collector can be ahead of this one
    int nameWidth = 0;
    int ageWidth = 0;
    for (const ComputerRow &one : m_model.rows()) {
        end = std::max(end, one.load.takenAt);
        nameWidth = std::max(nameWidth, style.width(one.load.machine, Look::Plain));
        ageWidth =
            std::max(ageWidth, style.width(texts::age(one.load.takenAt, now), Look::SmallDim));
    }
    const std::optional<Time> chartsEnd = charts ? std::optional(end) : std::nullopt;
    RowLine line(drawing, style, kLeft, right, kPadding, height);
    line.column(texts::age(row->load.takenAt, now), Look::SmallDim, ageWidth);
    if (isWide(viewWidth, style)) {
        nameWidth = std::min(nameWidth, (right - kLeft) / 3);
        line.text(row->load.machine, Look::Plain, nameWidth);
        arrangeShares(drawing, row->load, kLeft + nameWidth + kColumnGap,
                      right - ageWidth - kColumnGap, kPadding, shares, chartsEnd, style);
    } else {
        line.text(row->load.machine, Look::Plain);
        arrangeShares(drawing, row->load, kLeft + kIndent, right, kPadding + height, shares,
                      chartsEnd, style);
    }
    const QString toolTip = toolTipOf(*row, charts);
    for (RowPart &part : drawing.parts)
        part.toolTip = toolTip;
    return drawing;
}

} // namespace highraven
