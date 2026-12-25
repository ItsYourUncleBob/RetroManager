#include "Curation/TopListLocator.h"

#include <set>
#include <string>

#include "GameNames/TitleText.h"
#include "Path.h"

namespace RetroManager
{

using GenericData::Path;

std::filesystem::path TopListLocator::Find(const std::filesystem::path& folder, std::string_view systemId, std::string_view displayName)
{
    if (folder.empty())
        return {};
    std::error_code ec;
    const std::string id = TitleText::Lower(systemId);
    const std::string display = TitleText::Lower(displayName);
    std::filesystem::path byDisplay;
    for (const auto& entry : std::filesystem::directory_iterator(folder, ec))
    {
        if (!entry.is_regular_file(ec) || TitleText::Lower(Path::ToUtf8(entry.path().extension())) != ".txt")
            continue;
        const std::string stem = TitleText::Lower(Path::ToUtf8(entry.path().stem()));
        if (stem == id)
            return entry.path();
        if (!display.empty() && stem == display)
            byDisplay = entry.path();
    }
    return byDisplay;
}

} // namespace RetroManager
