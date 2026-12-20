#include "ui/rows/FieldColumns.h"

#include <algorithm>

namespace highraven::fieldcolumns
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kLetters = 17; // in a column

QString describe(const SessionField &field)
{
    return nameOf(field.level) + ": "_L1 + field.text;
}

} // namespace

std::vector<SessionField> pick(const std::vector<SessionField> &all,
                               const QList<GroupLevel> &columns)
{
    std::vector<SessionField> picked;
    for (const SessionField &field : all) {
        if (field.level == GroupLevel::Project || columns.contains(field.level))
            picked.push_back(field);
    }
    return picked;
}

void add(RowLine &line, const RowStyle &style, const std::vector<SessionField> &fields,
         int lettersLeft)
{
    const int letter = style.metrics(Look::Small).averageCharWidth();
    const int width = kLetters * letter;
    const int room = line.room() - lettersLeft * letter;
    const int count = std::clamp(room / (width + RowLine::kGap), 0, int(fields.size()));
    for (int i = count - 1; i >= 0; --i) {
        const SessionField &field = fields[size_t(i)];
        // Who owns a project says little from line to line.
        const QString text =
            field.level == GroupLevel::Project ? field.text.section(u'/', -1) : field.text;
        if (RowPart *part = line.column(text, Look::SmallDim, width)) {
            part->isRight = false;
            part->toolTip = field.text.isEmpty() ? QString() : describe(field);
        }
    }
    if (count > 0)
        line.reserve(RowLine::kGap); // what ends before them is no part of them
}

QString toolTip(const QString &title, const std::vector<SessionField> &all)
{
    QStringList lines{title};
    for (const SessionField &field : all) {
        if (!field.text.isEmpty())
            lines << describe(field);
    }
    return lines.join(u'\n');
}

} // namespace highraven::fieldcolumns
