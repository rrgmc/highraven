#include "ui/sessions/SelectionSeen.h"

#include "ui/data/CollectorData.h"

#include <QEvent>
#include <QWidget>

namespace highraven
{

SelectionSeen::SelectionSeen(CollectorData &data, QWidget &details)
    : m_data(data), m_details(details)
{
    m_wait.setSingleShot(true);
    m_wait.setInterval(kAfter);
    connect(&m_wait, &QTimer::timeout, this, [this] { emit m_data.sessionOpened(m_session); });
    details.installEventFilter(this);
}

void SelectionSeen::begin(const QString &session)
{
    if (!m_details.isVisible()) {
        end();
        return;
    }
    // A click tells of the selection twice: the button goes down, and up.
    if (m_wait.isActive() && session == m_session)
        return;
    m_session = session;
    m_wait.start();
}

void SelectionSeen::end()
{
    m_wait.stop();
}

bool SelectionSeen::eventFilter(QObject *watched, QEvent *event)
{
    // Its tab, its window or the app is out of sight.
    if (watched == &m_details && event->type() == QEvent::Hide)
        end();
    return QObject::eventFilter(watched, event);
}

} // namespace highraven
