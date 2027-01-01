#include "ui/sessions/CountsPreview.h"

#include "mirante/look/Card.h"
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
    const auto counted = previewCountedSessions(m_now, m_attention);
    for (const SessionPointer &known : counted) {
        const Session &session = known->session;
        m_sessions.insert(session.id, known);
        const Category category{session.category.id, session.category.name, session.category.color};
        if (!m_categories.categories.contains(category))
            m_categories.categories.append(category);
    }
    // The other project, machine and account have none, as a group needs none.
    const Session &first = counted.front()->session;
    m_looks.set(u"project"_s, u"shop"_s, {.icon = u"lucide:store"_s, .text = {}});
    m_looks.set(u"machine"_s, first.machine, {.icon = u"lucide:laptop"_s, .text = {}});
    m_looks.set(u"account"_s, first.account, {.icon = u"lucide:briefcase"_s, .text = {}});
    m_board = new CountsBoard(m_groups, m_colors, m_looks, this);
    m_board->setObjectName(u"previewBoard"_s);
    m_board->setAccessibleName(tr("Preview"));
    m_board->setAccessibleDescription(
        tr("The counts of invented sessions, as a panel with these settings shows them"));
    m_board->setFrameShape(QFrame::StyledPanel);

    auto *column = new QVBoxLayout(this);
    column->setContentsMargins(0, 0, 0, 0);
    column->addWidget(mirante::Card::makeHeading(tr("Preview"), this));
    column->addWidget(m_board, 1);
}

void CountsPreview::showCounts(const SessionCountsSettings &settings)
{
    m_groups = countGroups(settings.group, [this](const QList<GroupLevel> &levels) {
        return groupsOf(m_sessions, m_categories, {}, levels, {}, m_now, {}, m_attention);
    });
    // The real colors have none for what is invented.
    for (const SessionRow &row : m_groups.rows) {
        if (!row.value.isEmpty() && isPillLevel(row.level))
            m_colors.give(row.level, row.value);
    }
    m_board->setView(settings.view);
    m_board->setCentered(settings.centered);
    m_board->setIcons(settings.groupIcons);
    m_board->showAgain();
}

} // namespace highraven
