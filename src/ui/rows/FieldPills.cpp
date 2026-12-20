#include "ui/rows/FieldPills.h"

#include "ui/data/Texts.h"

#include <algorithm>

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

QString labelOf(const SessionField &field)
{
    return field.level == GroupLevel::Agent ? texts::agent(field.text) : field.text;
}

constexpr int kFieldGap = 4;

// The width that the first `count` of them may have so that all fit: only the long ones are cut.
int widestField(const RowLine &line, const std::vector<SessionField> &fields, int count)
{
    std::vector<int> widths;
    for (int i = 0; i < count; ++i)
        widths.push_back(line.pillWidth(labelOf(fields[size_t(i)])));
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

std::vector<SessionField> FieldPills::fieldsOf(const Session &session)
{
    std::vector<SessionField> fields = fieldsOf(session.project, session.machine, session.account);
    if (!session.agent.isEmpty())
        fields.insert(fields.begin(), {GroupLevel::Agent, session.agent, session.agentVersion});
    return fields;
}

int FieldPills::width(const RowLine &line, const std::vector<SessionField> &fields)
{
    int total = 0;
    for (const SessionField &field : fields)
        total += line.pillWidth(labelOf(field)) + kFieldGap;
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
            if (RowPart *pill = line.pill(labelOf(field), look.icon, look.colour, widest)) {
                pill->toolTip = look.toolTip;
                line.skip(kFieldGap - RowLine::kGap);
            } else if (field.level == GroupLevel::Agent) {
                if (RowPart *icon = line.icon(look.icon, Look::SmallDim)) {
                    icon->toolTip = look.toolTip;
                    icon->colour = look.colour;
                }
            }
        }
        return;
    }
}

} // namespace highraven
