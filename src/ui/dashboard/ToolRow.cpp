#include "ui/dashboard/ToolRow.h"

#include <QHBoxLayout>
#include <QMainWindow>
#include <QToolBar>

namespace highraven
{

ToolRow::ToolRow(QMainWindow *window) : m_row(new QHBoxLayout(this))
{
    m_row->setContentsMargins(4, 2, 4, 2);
    m_row->setSpacing(2);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);

    auto *bar = new QToolBar(tr("Dashboards"), window);
    bar->setObjectName(QStringLiteral("toolRow"));
    bar->setMovable(false);
    bar->setFloatable(false);
    bar->toggleViewAction()->setVisible(false);
    bar->addWidget(this);
    window->addToolBar(Qt::TopToolBarArea, bar);
    window->setUnifiedTitleAndToolBarOnMac(true);
    // Its menu would only offer to hide the row.
    window->setContextMenuPolicy(Qt::NoContextMenu);
}

// A toolbar gives a widget the room its hint asks for or none at all, so this asks for the least;
// the size policy takes the rest.
QSize ToolRow::sizeHint() const
{
    return {minimumSizeHint().width(), QWidget::sizeHint().height()};
}

} // namespace highraven
