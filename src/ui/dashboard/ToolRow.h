#pragma once

#include <QWidget>

class QHBoxLayout;
class QMainWindow;

namespace highraven
{

// The row right over a window's dashboard: the dashboards' tabs and the buttons. It is a toolbar,
// as the AppToolBar over it is, so on macOS both are one area with the title bar. It gives way when
// the window is narrow, instead of hiding behind the toolbar's arrow.
class ToolRow : public QWidget
{
    Q_OBJECT

public:
    explicit ToolRow(QMainWindow *window);

    QHBoxLayout *row() const { return m_row; }

    QSize sizeHint() const override;

private:
    QHBoxLayout *m_row = nullptr;
};

} // namespace highraven
