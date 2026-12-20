#include "hook/HookSettings.h"

#include "hook/HookJson.h"
#include "hook/HookSystem.h"

namespace highraven
{

HookSettings HookSettings::read(const std::filesystem::path &file)
{
    HookSettings settings;
    const auto text = hookReadFile(file, 64 * 1024);
    if (!text)
        return settings;
    const std::string_view object = jsonObject(*text);
    settings.isReadable = !object.empty();
    settings.disabled = settings.isReadable && jsonField(object, "disabled") == "true";
    return settings;
}

} // namespace highraven
