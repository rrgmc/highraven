#pragma once

#include "ui/sessions/SessionView.h"

#include <QMainWindow>

namespace highraven
{

// The details window of one session.
class SessionDetails : public QMainWindow
{
    Q_OBJECT

public:
    SessionDetails(CollectorData &collector, const QString &session,
                   const QList<QAction *> &appActions, QWidget *parent = nullptr);

    QString session() const { return m_view->session(); }
    // Null while it is not known.
    const SessionPointer &known() const { return m_view->known(); }

private:
    void makeMenus(const QList<QAction *> &appActions);

    SessionView *m_view = nullptr;
};

} // namespace highraven
