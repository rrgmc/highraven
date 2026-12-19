#include "ui/sessions/SessionWindows.h"

#include "platform/gui/Desktop.h"
#include "ui/sessions/SessionDetails.h"

namespace highraven
{

SessionWindows::SessionWindows(CollectorData &data, QObject *parent) : QObject(parent), m_data(data)
{
}

SessionWindows::~SessionWindows()
{
    for (const QPointer<SessionDetails> &window : std::as_const(m_windows))
        delete window;
}

SessionDetails *SessionWindows::open(const QString &session)
{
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
