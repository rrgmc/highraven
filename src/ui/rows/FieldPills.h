#pragma once

#include "protocol/PillLook.h"
#include "ui/data/SessionListModel.h"
#include "ui/rows/RowDrawing.h"

#include <QCoreApplication>

#include <vector>

namespace highraven
{

// What a session belongs to, as pills: the same in every list. Each has the look that was chosen
// for it (docs/pills.md), and always its full name in the tooltip.
class FieldPills
{
    Q_DECLARE_TR_FUNCTIONS(FieldPills)

public:
    // In their order, without the empty ones.
    static std::vector<SessionField> fieldsOf(const Session &session);
    // How one of them looks.
    static PillFace faceOf(const SessionField &field, const PillLooks &looks);
    // Of all of them, with none cut.
    static int width(const RowLine &line, const std::vector<SessionField> &fields,
                     const PillLooks &looks);
    // In the room that is left. The longest are cut first. When there is no room to say anything in
    // each, the last ones are left out, and at the least the icon of the first one stays. At the
    // right, the last one that shows ends where the room does.
    static void add(RowLine &line, const std::vector<SessionField> &fields, const PillLooks &looks,
                    SessionLook::Pills place = SessionLook::Pills::Left);

    // One that stands beside a title: its icon and its text without the outline of a pill, which
    // would draw the eye from the title. A long one is cut, and is its icon alone where that says
    // nothing.
    static int plainWidth(const RowLine &line, const SessionField &field, const PillLooks &looks);
    static void addPlain(RowLine &line, const SessionField &field, const PillLooks &looks);

    // The picture of a project, as a square of this side at the left of the line.
    static void addPicture(RowLine &line, const SessionField &project, const PillLooks &looks,
                           int side);

    // In columns, so that they line up from row to row.
    struct Column {
        GroupLevel level = GroupLevel::Project;
        int width = 0;

        bool operator==(const Column &) const = default;
    };
    // One for each field that a session of the list has, as wide as its widest pill.
    static std::vector<Column> columnsOf(const RowLine &line, const std::vector<SessionRow> &rows,
                                         const PillLooks &looks);
    static int width(const std::vector<Column> &columns);
    // Cut to this room, as add() does it: the widest first, and then without the last ones.
    static std::vector<Column> fitted(const RowLine &line, std::vector<Column> columns, int room);
    // At the right end of a line, or where its left end is now. The place of a field that this
    // session has nothing for stays empty.
    static void addInColumns(RowLine &line, const std::vector<SessionField> &fields,
                             const std::vector<Column> &columns, const PillLooks &looks,
                             SessionLook::Pills place = SessionLook::Pills::Right);
};

} // namespace highraven
