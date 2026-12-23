#include "ui/rows/FieldPills.h"

#include "ui/data/Texts.h"

#include <QSet>

#include <algorithm>
#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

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
    case GroupLevel::Agent:
        return {icons::forAgent(field.text), rowcolours::agent,
                FieldPills::tr("Agent: %1")
                    .arg(u"%1 %2"_s.arg(texts::agent(field.text), field.version).trimmed())};
    case GroupLevel::Project:
    case GroupLevel::Category:
    case GroupLevel::Status:
    case GroupLevel::State:
        break;
    }
    return {icons::Icon::Project, rowcolours::project,
            FieldPills::tr("Project: %1").arg(field.text)};
}

constexpr int kFieldGap = 4;

// The width that each may have so that all fit in the room: only the long ones are cut.
int widestOf(std::vector<int> widths, int room, int gap)
{
    std::ranges::sort(widths);
    const int count = int(widths.size());
    int left = room - (count - 1) * gap;
    for (int i = 0; i < count; ++i) {
        const int share = left / (count - i);
        if (widths[size_t(i)] > share)
            return share;
        left -= widths[size_t(i)];
    }
    return room; // nothing is cut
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

std::vector<SessionField> FieldPills::fieldsOf(const Session &session)
{
    std::vector<SessionField> fields = fieldsOf(session.project, session.machine, session.account);
    if (!session.agent.isEmpty())
        fields.insert(fields.begin(), {GroupLevel::Agent, session.agent, session.agentVersion});
    return fields;
}

PillFace FieldPills::faceOf(const SessionField &field, const PillLooks &looks)
{
    const PillLook chosen = looks.of(toText(field.level), field.text);
    const FieldLook own = lookOf(field);
    return {
        chosen.labelFor(field.level == GroupLevel::Agent ? texts::agent(field.text) : field.text),
        own.icon, chosen.icon, own.colour};
}

int FieldPills::width(const RowLine &line, const std::vector<SessionField> &fields,
                      const PillLooks &looks)
{
    int total = 0;
    for (const SessionField &field : fields)
        total += line.pillWidth(faceOf(field, looks).text) + kFieldGap;
    return fields.empty() ? 0 : total - kFieldGap;
}

void FieldPills::add(RowLine &line, const std::vector<SessionField> &fields, const PillLooks &looks)
{
    std::vector<int> widths;
    for (const SessionField &field : fields)
        widths.push_back(line.pillWidth(faceOf(field, looks).text));
    for (int count = int(fields.size()); count > 0; --count) {
        widths.resize(size_t(count));
        const int widest = widestOf(widths, line.room(), kFieldGap);
        if (widest < line.leastPillWidth() && count > 1)
            continue;
        for (int i = 0; i < count; ++i) {
            const SessionField &field = fields[size_t(i)];
            const PillFace face = faceOf(field, looks);
            const QString toolTip = lookOf(field).toolTip;
            if (RowPart *pill = line.pill(face, widest)) {
                pill->toolTip = toolTip;
                line.skip(kFieldGap - RowLine::kGap);
            } else if (field.level == GroupLevel::Agent) {
                if (RowPart *icon = line.icon(face.icon, Look::SmallDim)) {
                    icon->chosenIcon = face.chosenIcon;
                    icon->toolTip = toolTip;
                    icon->colour = face.colour;
                }
            }
        }
        return;
    }
}

std::vector<FieldPills::Column> FieldPills::columnsOf(const RowLine &line,
                                                      const std::vector<SessionRow> &rows,
                                                      const PillLooks &looks)
{
    std::vector<Column> columns;
    // In the order of SessionRow::fields.
    for (const GroupLevel level :
         {GroupLevel::Agent, GroupLevel::Project, GroupLevel::Machine, GroupLevel::Account}) {
        QSet<QString> measured; // a long list has few names
        int width = 0;
        for (const SessionRow &row : rows) {
            for (const SessionField &field : row.fields) {
                if (field.level != level || measured.contains(field.text))
                    continue;
                measured.insert(field.text);
                width = std::max(width, line.pillWidth(faceOf(field, looks).text));
            }
        }
        if (width > 0)
            columns.push_back({level, width});
    }
    return columns;
}

int FieldPills::width(const std::vector<Column> &columns)
{
    int total = 0;
    for (const Column &column : columns)
        total += column.width + RowLine::kGap;
    return columns.empty() ? 0 : total - RowLine::kGap;
}

std::vector<FieldPills::Column> FieldPills::fitted(const RowLine &line, std::vector<Column> columns,
                                                   int room)
{
    while (!columns.empty()) {
        std::vector<int> widths;
        for (const Column &column : columns)
            widths.push_back(column.width);
        const int widest = widestOf(std::move(widths), room, RowLine::kGap);
        if (widest < line.leastPillWidth() && columns.size() > 1) {
            columns.pop_back();
            continue;
        }
        for (Column &column : columns)
            column.width = std::min(column.width, widest);
        break;
    }
    return columns;
}

void FieldPills::addInColumns(RowLine &line, const std::vector<SessionField> &fields,
                              const std::vector<Column> &columns, const PillLooks &looks)
{
    for (auto column = columns.rbegin(); column != columns.rend(); ++column) {
        const auto field = std::ranges::find(fields, column->level, &SessionField::level);
        if (field == fields.end()) {
            line.reserve(column->width + RowLine::kGap);
            continue;
        }
        if (RowPart *pill = line.pillInColumn(faceOf(*field, looks), column->width))
            pill->toolTip = lookOf(*field).toolTip;
    }
}

} // namespace highraven
