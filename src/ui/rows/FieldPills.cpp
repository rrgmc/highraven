#include "ui/rows/FieldPills.h"

#include "protocol/NoticeText.h"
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
    QColor color;
    QString toolTip;
};

FieldLook lookOf(const SessionField &field)
{
    switch (field.level) {
    case GroupLevel::Machine:
        return {icons::Icon::Machine, rowcolors::machine,
                FieldPills::tr("Machine: %1").arg(field.text)};
    case GroupLevel::Account:
        return {icons::Icon::Account, rowcolors::account,
                FieldPills::tr("Account: %1").arg(field.text)};
    case GroupLevel::Agent:
        return {icons::forAgent(field.text), rowcolors::agent,
                FieldPills::tr("Agent: %1")
                    .arg(u"%1 %2"_s.arg(texts::agent(field.text), field.version).trimmed())};
    case GroupLevel::Project:
    case GroupLevel::Category:
    case GroupLevel::Status:
    case GroupLevel::Attention:
        break;
    }
    return {icons::Icon::Project, rowcolors::project,
            FieldPills::tr("Project: %1").arg(field.text)};
}

QString nameOf(const SessionField &field)
{
    switch (field.level) {
    case GroupLevel::Agent:
        return texts::agent(field.text);
    case GroupLevel::Project:
        return projectShortName(field.text);
    default:
        return field.text;
    }
}

constexpr int kFieldGap = 4;
constexpr int kWidestPlain = 160; // a longer one is cut, so that the title keeps its room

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

std::vector<SessionField> FieldPills::fieldsOf(const Session &session)
{
    std::vector<SessionField> fields;
    for (const GroupLevel level : kPillLevels) {
        SessionField field = fieldOf(session, level);
        if (!field.text.isEmpty())
            fields.push_back(std::move(field));
    }
    return fields;
}

PillFace FieldPills::faceOf(const SessionField &field, const PillLooks &looks)
{
    const PillLook chosen = looks.of(toText(field.level), field.text);
    const FieldLook own = lookOf(field);
    return {field.isIcon ? QString() : chosen.labelFor(nameOf(field)), own.icon, chosen.icon,
            own.color};
}

int FieldPills::width(const RowLine &line, const std::vector<SessionField> &fields,
                      const PillLooks &looks)
{
    int total = 0;
    for (const SessionField &field : fields)
        total += line.pillWidth(faceOf(field, looks).text) + kFieldGap;
    return fields.empty() ? 0 : total - kFieldGap;
}

void FieldPills::add(RowLine &line, const std::vector<SessionField> &fields, const PillLooks &looks,
                     SessionLook::Pills place)
{
    std::vector<int> widths;
    for (const SessionField &field : fields)
        widths.push_back(line.pillWidth(faceOf(field, looks).text));
    for (int count = int(fields.size()); count > 0; --count) {
        widths.resize(size_t(count));
        const int widest = widestOf(widths, line.room(), kFieldGap);
        if (widest < line.leastPillWidth() && count > 1)
            continue;
        if (place == SessionLook::Pills::Right) {
            int total = (count - 1) * kFieldGap;
            for (const int width : widths) {
                const bool isIcon = widest < width && widest < line.leastPillWidth();
                total += isIcon ? line.iconSize() : std::min(width, widest);
            }
            line.skip(std::max(0, line.room() - total));
        }
        for (int i = 0; i < count; ++i) {
            const SessionField &field = fields[size_t(i)];
            const PillFace face = faceOf(field, looks);
            const QString toolTip = lookOf(field).toolTip;
            if (RowPart *pill = line.pill(face, widest)) {
                pill->toolTip = toolTip;
                line.skip(kFieldGap - RowLine::kGap);
            } else if (count == 1) {
                if (RowPart *icon = line.icon(face.icon, Look::SmallDim)) {
                    icon->chosenIcon = face.chosenIcon;
                    icon->toolTip = toolTip;
                    icon->color = face.color;
                }
            }
        }
        return;
    }
}

int FieldPills::plainWidth(const RowLine &line, const SessionField &field, const PillLooks &looks)
{
    return std::min(line.pillWidth(faceOf(field, looks).text), kWidestPlain);
}

void FieldPills::addPlain(RowLine &line, const SessionField &field, const PillLooks &looks)
{
    PillFace face = faceOf(field, looks);
    RowPart *pill = line.pill(face, kWidestPlain);
    if (!pill) {
        face.text.clear();
        pill = line.pill(face);
    }
    if (!pill)
        return;
    pill->isPlain = true;
    pill->look = Look::SmallDim;
    pill->toolTip = lookOf(field).toolTip;
}

void FieldPills::addPicture(RowLine &line, const SessionField &project, const PillLooks &looks,
                            int side)
{
    if (RowPart *picture = line.shape(RowPart::Kind::Project, side, side)) {
        picture->text = project.text;
        picture->chosenIcon = looks.of(toText(project.level), project.text).icon;
        picture->toolTip = lookOf(project).toolTip;
    }
}

std::vector<FieldPills::Column> FieldPills::columnsOf(const RowLine &line,
                                                      const std::vector<SessionRow> &rows,
                                                      const PillLooks &looks)
{
    std::vector<Column> columns;
    for (const GroupLevel level : kPillLevels) {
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
                              const std::vector<Column> &columns, const PillLooks &looks,
                              SessionLook::Pills place)
{
    const bool isLeft = place == SessionLook::Pills::Left;
    const auto add = [&](const Column &column) {
        const auto field = std::ranges::find(fields, column.level, &SessionField::level);
        if (field == fields.end()) {
            if (isLeft)
                line.skip(column.width + RowLine::kGap);
            else
                line.reserve(column.width + RowLine::kGap);
            return;
        }
        if (RowPart *pill = line.pillInColumn(faceOf(*field, looks), column.width, !isLeft))
            pill->toolTip = lookOf(*field).toolTip;
    };
    // From the end where they start.
    if (isLeft)
        std::ranges::for_each(columns, add);
    else
        std::for_each(columns.rbegin(), columns.rend(), add);
}

} // namespace highraven
