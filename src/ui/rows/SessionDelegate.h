#pragma once

#include "ui/data/SessionContext.h"
#include "ui/data/SessionListModel.h"
#include "ui/rows/FieldPills.h"
#include "ui/rows/RowDelegate.h"
#include "ui/rows/SessionLines.h"

#include <QFont>
#include <QHash>

#include <chrono>
#include <optional>
#include <vector>

namespace highraven
{

// A line of the session list (docs/design.md, "A session's line"). A wide one has its pills and
// numbers in columns at the right; a narrow one has them on a second line. The title can have a
// line of its own under the status; then those of a narrow one are on the first.
class SessionDelegate : public RowDelegate
{
    Q_OBJECT

public:
    // The narrow form is for lists that are not so wide.
    static constexpr int kWideFrom = 600;

    SessionDelegate(const SessionRowModel &model, const SessionContext &context,
                    QObject *parent = nullptr);

    RowDrawing arrange(const QModelIndex &index, int width, int viewWidth,
                       const RowStyle &style) const override;
    int heightOf(const QModelIndex &index, int viewWidth, const RowStyle &style) const override;

protected:
    // Whether the highlight of the last active session goes after a while.
    virtual bool fadesHighlight() const { return m_model.look().highlightFades; }

private:
    // The mark of the last one that was active in its group.
    struct Highlight {
        qreal strength = 0;                 // 1 is all of it
        std::chrono::milliseconds lasts{0}; // as RowDrawing has it
    };
    Highlight highlightOf(const SessionRow &row) const;
    // Of the row of a group; invalid for none.
    QColor tintOf(const SessionRow &row) const;
    // Every other session of a group.
    bool isStriped(int row) const;
    void arrangeGroup(RowDrawing &drawing, const SessionRow &row, int width,
                      const RowStyle &style) const;
    void arrangeSession(RowDrawing &drawing, const SessionRow &row, int width, bool isNarrow,
                        const RowStyle &style) const;
    const std::vector<SessionLine> &linesOf(const SessionRow &row, bool isNarrow) const;
    // The status, the title, the pills and the numbers, on one line or two.
    void arrangeHead(RowLine line, std::optional<RowLine> second, SessionLine::Kind first,
                     const SessionRow &row, int width, bool isNarrow, const RowStyle &style) const;
    // Any line under them.
    void arrangeLine(RowLine line, const SessionLine &what, const SessionRow &row,
                     const RowStyle &style) const;

    // What the columns go by: every row of the list, so that they line up.
    struct Widest {
        QFont font;
        std::vector<FieldPills::Column> fields;
        bool isContextHigh = false; // of one of them
    };
    const Widest &widest(const RowLine &line, const RowStyle &style) const;

    const SessionRowModel &m_model;
    const SessionContext &m_context;
    mutable std::optional<Widest> m_widest; // until the rows change
    mutable std::vector<bool> m_stripes;    // as long

    // Of a session, so that its repositories are not put in order for each drawing.
    struct Lines {
        SessionPointer session;
        bool isNarrow = false;
        std::vector<SessionLine> lines;
    };
    mutable QHash<QString, Lines> m_lines; // until the rows, the look or the time change
};

} // namespace highraven
