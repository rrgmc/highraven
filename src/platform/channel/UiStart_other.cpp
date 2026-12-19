#include "platform/channel/UiOpener.h"
#include "platform/core/DetachedStart.h"
#include "platform/core/Programs.h"

namespace highraven
{

bool startUi(const AppPaths &paths, QString *error)
{
    return startDetached(programFile(QStringLiteral("highraven")), paths.arguments(), paths.root(),
                         error);
}

// The UI does it itself: UiChannel lets it.
void bringUiForward(const AppPaths & /*paths*/) {}

} // namespace highraven
