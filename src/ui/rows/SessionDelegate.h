#pragma once

#include "ui/data/SessionContext.h"
#include "ui/data/SessionListModel.h"
#include "ui/rows/FieldPills.h"
#include "ui/rows/RowDelegate.h"
#include "ui/rows/SessionLines.h"
#include "ui/rows/SessionParts.h"

#include <QFont>
#include <QHash>
#include <QSet>

#include <chrono>
#include <optional>
#include <vector>

namespace highraven
{

// The color of a group where each has one: that chosen for it, else its own, else the one that it
// was given. Invalid without any.
QColor colorOfGroup(const SessionRow &group, const GroupColors &colors);

// The icon that was chosen for a group, or the logo of an agent. Nothing where there would only be
// the general icon of its level.
std::optional<PillFace> iconOfGroup(const SessionRow &group, const PillLooks &looks);

// A line of the session list (docs/design.md, "A session's line"). A wide one has its pills and
// numbers in columns at the right; a narrow one has them on a second line, also at the right. The
// title can have a line of its own under the status; then those of a narrow one are on the first. A
// layout can have the pills at the left too.
class SessionDelegate : public RowDelegate
{
    Q_OBJECT

public:
    // The narrow form is for lists that are not so wide.
    static constexpr int kWideFrom = sessionlines::kWideFrom;

    SessionDelegate(const SessionRowModel &model, const SessionContext &context,
                    QObject *parent = nullptr);

    RowDrawing arrange(const QModelIndex &index, int width, int viewWidth,
                       const RowStyle &style) const override;
    int heightOf(const QModelIndex &index, int viewWidth, const RowStyle &style) const override;

    // The heading of a group as a tab: the same parts, no wider than they need.
    struct Tab {
        RowDrawing drawing; // its edge is the color of the group, which it can be without
        int width = 0;
    };
    Tab arrangeTab(const QModelIndex &index, const RowStyle &style) const;

protected:
    // Whether the highlight of the last active session goes after a while.
    virtual bool fadesHighlight() const
    {
        return m_model.rowsLook().highlight == RowsLook::Highlight::Fades;
    }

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
    // From the color to the counts. The name is no wider than `widestName`.
    void addHeading(RowLine &line, const SessionRow &row, int widestName,
                    const RowStyle &style) const;
    void arrangeSession(RowDrawing &drawing, const SessionRow &row, int width, int viewWidth,
                        const RowStyle &style) const;
    RowForm formOf(int viewWidth, const RowStyle &style) const;
    // Only until the next call: another row can move it.
    const std::vector<SessionLine> &linesOf(const SessionRow &row, const RowForm &form) const;
    // Of the square before the lines of a session, with its project. It is as high as the first
    // line, or as the first two where the title is on the second, so that no row is higher for it.
    // 0 when the look has none, or no session of the list has a project to show.
    int pictureSide(const RowStyle &style) const;
    // Where the lines of a session start, after that. In a narrow list only those that are beside it.
    int linesLeft(const SessionRow &row, const RowStyle &style) const;
    // Of the row of a session, with what the others ask for when all are to be as high.
    int sessionHeight(const SessionRow &row, const RowForm &form, const RowStyle &style) const;
    // Of the highest, but for branches and a question.
    int equalHeight(const RowForm &form, const RowStyle &style) const;
    // The status, the title, the pills and the numbers, on one line or two.
    void arrangeHead(RowLine line, std::optional<RowLine> second, SessionLine::Kind first,
                     const SessionRow &row, int width, int viewWidth, const RowForm &form,
                     const RowStyle &style) const;
    // What stands after the title, on its line.
    struct AfterTitle {
        int project = 0; // how wide it is, when it is there
        std::vector<SessionParts::Tag> tags;
        int pulls = 0; // how wide the pull requests are
        int width = 0; // of everything
    };
    AfterTitle afterTitle(const RowLine &line, const SessionRow &row, const RowForm &form,
                          bool hasDetails, const RowStyle &style) const;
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

    // Where the pills start that follow the status on its own line, from where the line does: one
    // place for all rows. It is a guess of the widest status, and grows when a row needs more. It
    // never goes back while the list keeps its layout, so that the pills do not jump each time
    // that a status changes. Up to half of the `room`; a longer status has its pills after it.
    int pillsStart(bool isNarrow, int room, const RowStyle &style) const;
    int widestStatus(bool isNarrow, const RowStyle &style) const; // of the guess and every row

    // What is in columns at the right of a wide list's first line.
    struct HeadColumns;
    // By the line and the whole list, never by a row, so that every row has the same ones. The bar
    // is as wide as the look has it, before the titles are looked at. `progressNumbers` is the room
    // for those after it, 0 without a column of the progress.
    HeadColumns headColumns(const RowLine &line, int progressNumbers, const RowStyle &style) const;

    // The column of the progress. Its bars are all as wide as each other. They get shorter before
    // a title is cut, and a row whose title has no room beside the shortest one has a ring in its
    // place, before its numbers. A title that is longer still is cut, so that no title changes how
    // high its row is.
    //
    // Each number has a place of its own in all rows, as long as no other part of a row loses
    // anything for that but the length of its bar. Else the numbers of a row follow each other.
    struct ProgressColumn {
        QFont font;
        int viewWidth = 0;
        int bar = 0;                               // 0 without such a column
        QSet<QString> rings;                       // the keys of the rows with a ring
        int numbers = 0;                           // the room for them
        SessionParts::ProgressNumbers places = {}; // empty when they follow each other
    };
    const ProgressColumn &progressColumn(int viewWidth, const RowStyle &style) const;
    int statusWidth(const RowLine &line, const Session &session) const;
    // What the first line of a row needs so that nothing at its left is cut.
    int headWidth(const RowLine &line, const SessionRow &row, const RowStyle &style) const;

    // How wide the bars of the progress are in all rows with a line for it, when the look has wide
    // ones: half of the line, or without the step all that the widest numbers leave, up to a limit.
    // As pillsStart(), it only gets narrower while the list keeps its layout. 0 for the usual bars.
    int progressBarWidth(int room, int numbers) const;
    // What the numbers of the progress need, of all rows. In the column 0 when no row has any, as
    // there is no column then.
    struct WidestNumbers {
        QFont font;
        int together = 0;                          // of the row that needs most
        SessionParts::ProgressNumbers places = {}; // with the widest of each
        bool isMeasured = false;                   // since the rows changed
    };
    const WidestNumbers &widestNumbers(bool isInColumn, const RowStyle &style) const;

    const SessionRowModel &m_model;
    const SessionContext &m_context;
    mutable std::optional<Widest> m_widest;    // until the rows change
    mutable std::vector<bool> m_stripes;       // as long
    mutable std::optional<bool> m_hasPictures; // as long
    struct PillsStart {
        QFont font;
        int width = 0;
        bool isMeasured = false; // since the rows changed
    };
    mutable PillsStart m_pillsStart[2]; // wide and narrow, until the look changes
    mutable WidestNumbers m_numbers[2]; // on the line of the progress and in its column, as long
    mutable std::optional<ProgressColumn> m_progressColumn; // as long as m_equalHeight

    // Of a session, so that its repositories are not put in order for each drawing.
    struct Lines {
        SessionPointer session;
        RowForm form;
        std::vector<SessionLine> lines;
    };
    mutable QHash<QString, Lines> m_lines; // until the rows, the look or the time change
    struct EqualHeight {
        QFont font;
        RowForm form;
        int height = 0;
    };
    mutable std::optional<EqualHeight> m_equalHeight; // as long, and until any row changes
};

} // namespace highraven
