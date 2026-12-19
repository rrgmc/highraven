#include "ui/MainWindow.h"

namespace highraven
{

MainWindow::MainWindow(const AppPaths &paths, QWidget *parent) : QMainWindow(parent)
{
    setWindowTitle(paths.titled(QStringLiteral("High Raven")));
    resize(1100, 700);
}

} // namespace highraven
