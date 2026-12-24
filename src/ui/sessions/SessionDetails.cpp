#include "ui/sessions/SessionDetails.h"

#include "ui/WindowMenu.h"

#include <QAction>

namespace highraven
{

using namespace Qt::StringLiterals;

SessionDetails::SessionDetails(CollectorData &collector, const QString &session,
                               const QList<QAction *> &appActions, QWidget *parent)
    : QMainWindow(parent), m_view(new SessionView(collector, session, this))
{
    setObjectName(u"sessionDetails"_s);
    resize(980, 700);
    makeMenus(appActions);
    setCentralWidget(m_view);
    setWindowTitle(m_view->title());
    connect(m_view, &SessionView::titleChanged, this, &QWidget::setWindowTitle);
}

void SessionDetails::makeMenus(const QList<QAction *> &appActions)
{
    auto *close = new QAction(tr("Close"), this);
    close->setShortcuts({QKeySequence(QKeySequence::Close), QKeySequence(Qt::Key_Escape)});
    connect(close, &QAction::triggered, this, &QWidget::close);
    addAction(close);
    addMacMenus(this, close, appActions);
}

} // namespace highraven
