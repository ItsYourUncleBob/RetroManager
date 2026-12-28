#include "Imaging/MediaName.h"

#include <optional>

#include "Browser/ExportNames.h"
#include "Export/ExportPathRules.h"

namespace RetroManager
{

std::string MediaName::Of(std::string_view romPath)
{
    while (!romPath.empty() && (romPath.front() == '/' || romPath.front() == '\\'))
        romPath.remove_prefix(1);
    const std::optional<std::string> clean = ExportPathRules::CleanRelative(romPath, true);
    if (!clean || clean->empty())
        return {};
    std::string name = *clean;
    const std::size_t slash = name.find_last_of('/');
    const std::size_t start = slash == std::string::npos ? 0 : slash + 1;
    const std::size_t dot = name.find_last_of('.');
    if (dot != std::string::npos && dot > start)
        name.erase(dot);
    return name;
}

bool MediaName::IsUsable(std::string_view mediaName)
{
    if (mediaName.empty())
        return false;
    while (true)
    {
        const std::size_t slash = mediaName.find('/');
        if (!ExportNames::IsSafe(mediaName.substr(0, slash)))
            return false;
        if (slash == std::string_view::npos)
            return true;
        mediaName.remove_prefix(slash + 1);
    }
}

} // namespace RetroManager
