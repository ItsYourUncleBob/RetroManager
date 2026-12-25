#pragma once

#include <filesystem>
#include <string_view>

namespace RetroManager
{

// Finds the list file of a system in the folder of top-games lists (the application setting `TopListsFolder`).
class TopListLocator
{
public:
    TopListLocator() = delete;

    // The `.txt` file of the folder whose name (without the extension, any case) is the system's id or display name, or an empty path when
    // there is none (or the folder cannot be read).
    [[nodiscard]] static std::filesystem::path Find(const std::filesystem::path& folder, std::string_view systemId, std::string_view displayName);
};

} // namespace RetroManager
