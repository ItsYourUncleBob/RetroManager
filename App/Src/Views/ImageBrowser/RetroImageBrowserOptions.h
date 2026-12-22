#pragma once

#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace RetroManager
{

// What the image browser panel needs to know about its image source.
struct RetroImageBrowserOptions
{
    // The name of the source in the project.
    std::string title;
    // The image file, absolute.
    std::filesystem::path imagePath;
    // (source name, root folder) of every folder source of the project: an export is never written inside one.
    std::vector<std::pair<std::string, std::filesystem::path>> protectedFolders;
};

} // namespace RetroManager
