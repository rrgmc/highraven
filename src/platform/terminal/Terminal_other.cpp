#include "platform/terminal/Terminal.h"

namespace highraven
{

ShownTerminal showTerminal(const ProcessIdentity & /*process*/, const QString & /*tabsFile*/)
{
    return {ShownTerminal::What::Nothing,
            QStringLiteral("showing a terminal is not possible on this system yet")};
}

} // namespace highraven
