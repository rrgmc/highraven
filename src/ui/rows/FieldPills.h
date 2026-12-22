#pragma once

#include "ui/data/SessionListModel.h"
#include "ui/rows/RowDrawing.h"

#include <QCoreApplication>

#include <vector>

namespace highraven
{

// What a session belongs to, as pills: the same in every list.
class FieldPills
{
    Q_DECLARE_TR_FUNCTIONS(FieldPills)

public:
    // Without the empty ones.
    static std::vector<SessionField> fieldsOf(const QString &project, const QString &machine,
                                              const QString &account = {});
    // The agent too, before them.
    static std::vector<SessionField> fieldsOf(const Session &session);
    // Of all of them, with none cut.
    static int width(const RowLine &line, const std::vector<SessionField> &fields);
    // In the room that is left. The longest are cut first. When there is no room to say anything in
    // each, the last ones are left out, and of an agent alone only its icon stays.
    static void add(RowLine &line, const std::vector<SessionField> &fields);

    // At the right end of a line, in columns, so that they line up from row to row.
    struct Column {
        GroupLevel level = GroupLevel::Project;
        int width = 0;

        bool operator==(const Column &) const = default;
    };
    // One for each field that a session of the list has, as wide as its widest pill.
    static std::vector<Column> columnsOf(const RowLine &line, const std::vector<SessionRow> &rows);
    static int width(const std::vector<Column> &columns);
    // Cut to this room, as add() does it: the widest first, and then without the last ones.
    static std::vector<Column> fitted(const RowLine &line, std::vector<Column> columns, int room);
    // The place of a field that this session has nothing for stays empty.
    static void addInColumns(RowLine &line, const std::vector<SessionField> &fields,
                             const std::vector<Column> &columns);
};

} // namespace highraven
