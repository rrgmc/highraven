// Stands in for the app in the tests: starts the collector of a data folder with CollectorStarter,
// and says on stdout when it has started and when it runs. With HIGHRAVEN_TEST_LIMIT it stands in
// for a test that runs out of time (support/TestLimits.h). Usage: collector_starter_app
// <data folder> <highraven-collector>.
#include "TestCollector.h"
#include "platform/core/Console.h"
#include "tray/CollectorStarter.h"

#include <QCoreApplication>

using namespace highraven;

int main(int argc, char *argv[])
{
    const QCoreApplication application(argc, argv);
    const QStringList arguments = QCoreApplication::arguments();
    if (arguments.size() != 3) {
        printErrorLine(QStringLiteral("usage: collector_starter_app <data folder> <collector>"));
        return 2;
    }
    CollectorStarter::Options options;
    options.program = arguments.at(2);
    options.hasService = [] { return false; };
    testing::TestStarter starter(AppPaths(arguments.at(1)), options);
    QObject::connect(&starter, &CollectorStarter::changed, &starter, [&starter] {
        if (starter.state() == CollectorStarter::State::Running)
            printLine(QStringLiteral("running %1").arg(starter.processId()));
    });
    starter.start();
    printLine(QStringLiteral("started %1").arg(testing::startedCollector(starter)));
    return QCoreApplication::exec();
}
