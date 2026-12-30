#include "ui/rows/FieldColumns.h"

#include <QSet>

#include <algorithm>
#include <array>
#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kMostLetters = 20; // in a column
// The last one is the first to go in a narrow panel.
constexpr std::array kOrder{GroupLevel::Project, GroupLevel::Machine, GroupLevel::Account};

} // namespace

FieldColumns::FieldColumns(const RowModel &model, const SessionContext &context,
                           std::function<Fields()> all, QObject *parent)
    : QObject(parent), m_context(context), m_all(std::move(all))
{
    connect(&model, &RowModel::updated, this, &FieldColumns::forget);
    connect(&context, &SessionContext::looksChanged, this, &FieldColumns::forget);
}

void FieldColumns::setShown(const QList<GroupLevel> &levels)
{
    m_shown = levels;
    forget();
}

void FieldColumns::add(RowLine &line, const RowStyle &style, const Fields &fields,
                       int lettersLeft) const
{
    const PillLooks &looks = m_context.looks();
    const int letter = style.metrics(Look::Small).averageCharWidth();
    if (!m_columns || m_font != style.font(Look::Small)) {
        m_font = style.font(Look::Small);
        m_columns.emplace();
        QSet<std::pair<GroupLevel, QString>> measured; // a long list has few names
        for (const SessionField &field : m_all()) {
            if (field.text.isEmpty() ||
                (field.level != GroupLevel::Project && !m_shown.contains(field.level)) ||
                measured.contains({field.level, field.text}))
                continue;
            measured.insert({field.level, field.text});
            const int width =
                std::min(FieldPills::width(line, {field}, looks), kMostLetters * letter);
            const auto column =
                std::ranges::find(*m_columns, field.level, &FieldPills::Column::level);
            if (column == m_columns->end())
                m_columns->push_back({field.level, width});
            else
                column->width = std::max(column->width, width);
        }
        std::ranges::sort(*m_columns, {}, [](const FieldPills::Column &column) {
            return std::ranges::find(kOrder, column.level) - kOrder.begin();
        });
    }
    std::vector<FieldPills::Column> columns = *m_columns;
    while (!columns.empty() &&
           FieldPills::width(columns) + 2 * RowLine::kGap > line.room() - lettersLeft * letter)
        columns.pop_back();
    if (columns.empty())
        return;
    Fields known;
    std::ranges::copy_if(fields, std::back_inserter(known),
                         [](const SessionField &field) { return !field.text.isEmpty(); });
    FieldPills::addInColumns(line, known, columns, looks);
    line.reserve(RowLine::kGap); // what ends before them is no part of them
}

QString FieldColumns::toolTip(const QString &title, const Fields &fields)
{
    QStringList lines{title};
    for (const SessionField &field : fields) {
        if (!field.text.isEmpty())
            lines << nameOf(field.level) + ": "_L1 + field.text;
    }
    return lines.join(u'\n');
}

} // namespace highraven
