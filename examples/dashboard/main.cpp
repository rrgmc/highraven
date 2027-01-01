// An example of an app that shows dashboards with panels of its own. Read it in this order:
//
// - NotePanel, the simplest panel: a text and its settings.
// - ListPanel, a panel with a count for its header and its tab.
// - ExampleDashboards, what every app gives the library.
// - ExampleWindow, the tabs and the dashboards.
//
//     highraven_dashboard_example [folder]
//
// Start only one at a time with the same folder: each would write over the files of the other.
#include "ExampleDashboards.h"
#include "ExampleWindow.h"
#include "look/AppStyle.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QStandardPaths>

int main(int argc, char *argv[])
{
    const QApplication application(argc, argv);
    // They name the folder below. The last one is also in the text of a panel whose type this
    // version does not have.
    QApplication::setOrganizationName(QStringLiteral("Dashboard Library Example"));
    QApplication::setApplicationName(QStringLiteral("dashboard-example"));
    QApplication::setApplicationDisplayName(QStringLiteral("Dashboard Example"));
    // The widgets of the library are drawn for this style.
    QApplication::setStyle(new highraven::AppStyle);

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Shows dashboards with notes and lists."));
    parser.addHelpOption();
    parser.addPositionalArgument(QStringLiteral("folder"),
                                 QStringLiteral("Where the dashboards are kept."),
                                 QStringLiteral("[folder]"));
    parser.process(application);
    const QString folder = parser.positionalArguments().value(
        0, QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));

    // Before the window, so that it goes after it: the pages in the window use it to the end.
    example::ExampleDashboards dashboards(folder);
    example::ExampleWindow window(dashboards);
    window.show();
    return QApplication::exec();
}
