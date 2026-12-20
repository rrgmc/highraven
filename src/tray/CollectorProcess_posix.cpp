#include "tray/CollectorProcess.h"

namespace highraven
{

// A session of its own, where no signal to the app's process group reaches it, without what the app
// has open, and with SIGPIPE ignored.
void prepareCollectorProcess(QProcess &process)
{
    using Flag = QProcess::UnixProcessFlag;
    process.setUnixProcessParameters(Flag::CreateNewSession | Flag::ResetSignalHandlers |
                                     Flag::IgnoreSigPipe | Flag::CloseFileDescriptors);
}

bool hasCollectorService(const AppPaths &)
{
    return false;
}

} // namespace highraven
