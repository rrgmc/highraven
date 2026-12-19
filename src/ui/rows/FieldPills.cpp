#include "ui/rows/FieldPills.h"

#include <algorithm>

namespace highraven
{

namespace
{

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
                FieldPills::tr("Machine: %1").arg(field.text)};
    case GroupLevel::Account:
        return {icons::Icon::Account, rowcolours::account,
                FieldPills::tr("Account: %1").arg(field.text)};
    case GroupLevel::Project:
    case GroupLevel::Category:
    case GroupLevel::State:
    case GroupLevel::Agent:
        break;
    }
    return {icons::Icon::Project, rowcolours::project,
            FieldPills::tr("Project: %1").arg(field.text)};
}

constexpr int kFieldGap = 4;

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

} // namespace

std::vector<SessionField> FieldPills::fieldsOf(const QString &project, const QString &machine,
                                               const QString &account)
{
    std::vector<SessionField> fields;
    for (SessionField field :
         {SessionField{GroupLevel::Project, project}, SessionField{GroupLevel::Machine, machine},
          SessionField{GroupLevel::Account, account}}) {
        if (!field.text.isEmpty())
            fields.push_back(std::move(field));
    }
    return fields;
}

int FieldPills::width(const RowLine &line, const std::vector<SessionField> &fields)
{
    int total = 0;
    for (const SessionField &field : fields)
        total += line.pillWidth(field.text) + kFieldGap;
    return fields.empty() ? 0 : total - kFieldGap;
}

void FieldPills::add(RowLine &line, const std::vector<SessionField> &fields)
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

} // namespace highraven
