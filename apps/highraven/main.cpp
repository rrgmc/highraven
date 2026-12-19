#include "platform/core/Console.h"
#include "platform/core/StartOptions.h"
#include "platform/gui/GuiApplication.h"
#include "ui/MainWindow.h"

#include <QApplication>

using namespace highraven;

int main(int argc, char *argv[])
{
    const StartOptions options = StartOptions::parse(programArguments(argc, argv));
    if (const auto code = options.answer(QStringLiteral("highraven")))
        return *code;

    const QApplication application(argc, argv);
    const AppPaths paths(options.dataFolder);
    setUpGuiApplication(paths, App::Ui);
    MainWindow window(paths);
    window.show();
    return QApplication::exec();
}
