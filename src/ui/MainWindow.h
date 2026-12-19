#pragma once

#include "platform/core/AppPaths.h"

#include <QMainWindow>

namespace highraven
{

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(const AppPaths &paths, QWidget *parent = nullptr);
};

} // namespace highraven
