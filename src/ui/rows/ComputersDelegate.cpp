#include "ui/rows/ComputersDelegate.h"

#include "ui/data/Texts.h"
#include "ui/rows/ShareMeter.h"

#include <algorithm>
#include <optional>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kPadding = 4;
constexpr int kLeft = 10;
constexpr int kIndent = 8;
constexpr int kColumnGap = 2 * RowLine::kGap;

// By the height of the text, as heightOf() measures none.
bool isWide(int viewWidth, const RowStyle &style)
{
    return viewWidth >= 30 * style.lineHeight();
}

QString toolTipOf(const ComputerRow &row)
{
    const MachineLoad &load = row.load;
    QStringList lines{load.machine, u"%1: %2"_s.arg(texts::cpu(), texts::share(load.cpu)),
                      u"%1: %2"_s.arg(texts::memory(), texts::share(load.memory)),
                      ComputersDelegate::tr("Read %1").arg(texts::fullMoment(load.takenAt))};
    if (row.isOld)
        lines << ComputersDelegate::tr("It has sent nothing since.");
    return lines.join(u'\n');
}

// Both shares, between these edges. Every row has the same columns, as nothing here depends on it.
void arrangeShares(RowDrawing &drawing, const MachineLoad &load, int left, int right, int top,
                   const RowStyle &style)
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
    int bar = std::min(sharemeter::kMostWidth, (right - left - withoutBars()) / 2 - RowLine::kGap);
    if (bar < sharemeter::kLeastWidth / 2)
        bar = 0;

    int at = left;
    const auto add = [&](const QString &name, const std::optional<int> &share) {
        const int nameWidth = style.width(name, Look::Dim);
        const int forShare = (bar > 0 ? bar + RowLine::kGap : 0) + number;
        RowLine names(drawing, style, at, std::min(right, at + nameWidth), top, style.lineHeight());
        names.text(name, Look::Dim);
        at += nameWidth + RowLine::kGap;
        RowLine line(drawing, style, at, std::min(right, at + forShare), top, style.lineHeight());
        if (!share) {
            // Cut short, the word would say nothing. The tooltip has it.
            const QString unknown = texts::share(share);
            line.text(style.width(unknown, Look::SmallDim) <= forShare ? unknown : u"?"_s,
                      Look::SmallDim);
        } else {
            if (bar > 0)
                sharemeter::placeBar(line, *share, bar);
            sharemeter::placeNumber(line, *share, style);
        }
        at += forShare + kColumnGap;
    };
    add(cpu, load.cpu);
    add(memory, load.memory);
}

} // namespace

ComputersDelegate::ComputersDelegate(const ComputersModel &model, QObject *parent)
    : RowDelegate(parent), m_model(model)
{
}

int ComputersDelegate::heightOf(const QModelIndex &index, int viewWidth,
                                const RowStyle &style) const
{
    const int lines = isWide(viewWidth, style) ? 1 : 2;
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
    const int height = style.lineHeight();
    // By all the rows, so that every one has the same columns.
    const Time now = currentTime();
    int nameWidth = 0;
    int ageWidth = 0;
    for (const ComputerRow &one : m_model.rows()) {
        nameWidth = std::max(nameWidth, style.width(one.load.machine, Look::Plain));
        ageWidth =
            std::max(ageWidth, style.width(texts::age(one.load.takenAt, now), Look::SmallDim));
    }
    RowLine line(drawing, style, kLeft, right, kPadding, height);
    line.column(texts::age(row->load.takenAt, now), Look::SmallDim, ageWidth);
    if (isWide(viewWidth, style)) {
        nameWidth = std::min(nameWidth, (right - kLeft) / 3);
        line.text(row->load.machine, Look::Plain, nameWidth);
        arrangeShares(drawing, row->load, kLeft + nameWidth + kColumnGap,
                      right - ageWidth - kColumnGap, kPadding, style);
    } else {
        line.text(row->load.machine, Look::Plain);
        arrangeShares(drawing, row->load, kLeft + kIndent, right, kPadding + height, style);
    }
    const QString toolTip = toolTipOf(*row);
    for (RowPart &part : drawing.parts)
        part.toolTip = toolTip;
    return drawing;
}

} // namespace highraven
