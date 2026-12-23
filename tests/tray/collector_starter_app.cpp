// Starts the collector of a data folder with CollectorStarter, and says on stdout when it has
// started and when it runs. Usage: collector_starter_app app|test <data folder>
// <highraven-collector>. As `app` it stands in for the app, whose collector outlives it, and as
// `test` for a test, whose collector ends with it (support/TestGuard.h), also when it runs out of
// time (HIGHRAVEN_TEST_LIMIT, support/TestLimits.h).
#include "TestCollector.h"
#include "platform/core/Console.h"
#include "tray/CollectorStarter.h"

#include <QCoreApplication>

#include <memory>

using namespace highraven;

int main(int argc, char *argv[])
{
    const QCoreApplication application(argc, argv);
    const QStringList arguments = QCoreApplication::arguments();
    const bool isTest = arguments.value(1) == QStringLiteral("test");
    if (arguments.size() != 4 || (!isTest && arguments.at(1) != QStringLiteral("app"))) {
        printErrorLine(
            QStringLiteral("usage: collector_starter_app app|test <data folder> <collector>"));
        return 2;
    }
    CollectorStarter::Options options;
    options.program = arguments.at(3);
    options.hasService = [] { return false; };
    const AppPaths paths(arguments.at(2));
    const std::unique_ptr<CollectorStarter> starter =
        isTest ? std::make_unique<testing::TestStarter>(paths, options)
               : std::make_unique<CollectorStarter>(paths, options);
    QObject::connect(starter.get(), &CollectorStarter::changed, starter.get(), [&starter] {
        if (starter->state() == CollectorStarter::State::Running)
            printLine(QStringLiteral("running %1").arg(starter->processId()));
    });
    starter->start();
    printLine(QStringLiteral("started %1").arg(testing::startedCollector(*starter)));
    return QCoreApplication::exec();
}
