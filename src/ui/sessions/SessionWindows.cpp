#include "ui/sessions/SessionWindows.h"

#include "platform/gui/Desktop.h"
#include "ui/sessions/SessionDetails.h"

#include <utility>

namespace highraven
{

SessionWindows::SessionWindows(CollectorData &data, QObject *parent) : QObject(parent), m_data(data)
{
    m_wait.setSingleShot(true);
    connect(&m_wait, &QTimer::timeout, this, &SessionWindows::showNow);
    connect(&data, &CollectorData::reloaded, this, [this] {
        if (m_data.isLoaded())
            showNow();
    });
}

SessionWindows::~SessionWindows()
{
    for (const QPointer<SessionDetails> &window : std::as_const(m_windows))
        delete window;
}

void SessionWindows::setSelectInList(SelectInList select, std::chrono::milliseconds wait)
{
    m_selectInList = std::move(select);
    m_wait.setInterval(wait);
}

void SessionWindows::show(const QString &session)
{
    m_wanted = session;
    if (m_selectInList && !m_data.isLoaded())
        m_wait.start();
    else
        showNow();
}

void SessionWindows::showNow()
{
    m_wait.stop();
    const QString session = std::exchange(m_wanted, {});
    if (session.isEmpty())
        return;
    if (m_selectInList && m_selectInList(session)) {
        emit m_data.sessionOpened(session);
        return;
    }
    // While the app is hidden, its window would have no menu bar and no icon in the Dock.
    desktop::setInDock(true);
    open(session);
}

// By value: the ID may be of a row, which can be gone once the collector knows.
SessionDetails *SessionWindows::open(QString session)
{
    emit m_data.sessionOpened(session);
    QPointer<SessionDetails> &window = m_windows[session];
    if (window) {
        desktop::showInFront(window);
        return window;
    }
    window = new SessionDetails(m_data, session, m_appActions);
    window->setAttribute(Qt::WA_DeleteOnClose);
    // Closing the main window ends the program, whatever else is open.
    window->setAttribute(Qt::WA_QuitOnClose, false);
    connect(window, &QObject::destroyed, this, [this, session] {
        if (const auto found = m_windows.constFind(session); found != m_windows.cend() && !*found)
            m_windows.erase(found);
    });
    desktop::showInFront(window);
    return window;
}

} // namespace highraven
