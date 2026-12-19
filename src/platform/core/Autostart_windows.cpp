#include "platform/core/RunKeyAutostart.h"

namespace highraven
{

std::unique_ptr<Autostart> makeAutostart(const AutostartEntry &entry)
{
    return std::make_unique<RunKeyAutostart>(entry, systemRegistry());
}

} // namespace highraven
