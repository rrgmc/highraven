#include "ui/sessions/CountsPreview.h"

#include "dialogs/Card.h"
#include "ui/rows/CountsBoard.h"
#include "ui/sessions/PreviewSessions.h"

#include <QLabel>
#include <QVBoxLayout>

namespace highraven
{

using namespace Qt::StringLiterals;

CountsPreview::CountsPreview(const CollectorData &collector, QWidget *parent)
    : QWidget(parent), m_attention(collector.attention()), m_colors(collector.groupColors())
{
    setObjectName(u"countsPreview"_s);
    for (const SessionPointer &known : previewCountedSessions(m_now, m_attention)) {
        const Session &session = known->session;
        m_sessions.insert(session.id, known);
        const Category category{session.category.id, session.category.name, session.category.color};
        if (!m_categories.categories.contains(category))
            m_categories.categories.append(category);
    }
    m_board = new CountsBoard(m_groups, m_colors, this);
    m_board->setObjectName(u"previewBoard"_s);
    m_board->setAccessibleName(tr("Preview"));
    m_board->setAccessibleDescription(
        tr("The counts of invented sessions, as a panel with these settings shows them"));
    m_board->setFrameShape(QFrame::StyledPanel);

    auto *column = new QVBoxLayout(this);
    column->setContentsMargins(0, 0, 0, 0);
    column->addWidget(Card::makeHeading(tr("Preview"), this));
    column->addWidget(m_board, 1);
}

void CountsPreview::showCounts(const QList<GroupLevel> &group, CountsView view, bool centered)
{
    m_groups = countGroups(group, [this](const QList<GroupLevel> &levels) {
        return groupsOf(m_sessions, m_categories, {}, levels, {}, m_now, {}, m_attention);
    });
    // The real colors have none for what is invented.
    for (const SessionRow &row : m_groups.rows) {
        if (!row.value.isEmpty() && isPillLevel(row.level))
            m_colors.give(row.level, row.value);
    }
    m_board->setView(view);
    m_board->setCentered(centered);
    m_board->showAgain();
}

} // namespace highraven
