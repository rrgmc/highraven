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
};

} // namespace highraven
