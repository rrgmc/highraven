#include "platform/channel/UiOpener.h"
#include "platform/core/ChildProcess.h"
#include "platform/core/DetachedStart.h"
#include "platform/core/Programs.h"

namespace highraven
{

namespace
{

// "/…/highraven.app"; empty where the UI is not in a bundle.
QString bundle()
{
    const QString program = programFile(QStringLiteral("highraven"));
    const qsizetype inside = program.indexOf(QStringLiteral(".app/Contents/MacOS/"));
    return inside < 0 ? QString() : program.first(inside + 4);
}

// Starts the app, or brings the one that runs to the front.
bool open(const QString &app, QString *error)
{
    ChildCommand open;
    open.program = QStringLiteral("/usr/bin/open");
    open.arguments = {app};
    const ChildResult result = runChild(open);
    if (!result.succeeded() && error)
        *error = QString::fromUtf8(result.errorOutput).trimmed();
    return result.succeeded();
}

} // namespace

bool startUi(const AppPaths &paths, QString *error)
{
    // A test copy is the same app to the system, which would show the one that already runs.
    if (const QString app = bundle(); !app.isEmpty() && !paths.isTest())
        return open(app, error);
    return startDetached(programFile(QStringLiteral("highraven")), paths.arguments(), paths.root(),
                         error);
}

void bringUiForward(const AppPaths &paths)
{
    if (const QString app = bundle(); !app.isEmpty() && !paths.isTest())
        open(app, nullptr);
}

} // namespace highraven
