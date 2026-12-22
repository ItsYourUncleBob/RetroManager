#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace RetroManager
{

// The rule that an export never writes into a source of the project: a destination inside the root folder of a folder source is refused.
// (An image file's own folder is not refused: the image is never written, and the user may well keep exports beside it.)
class ExportDestination
{
public:
    ExportDestination() = delete;

    // An empty text when `destination` (a folder, or a file to be written) may be used; otherwise the reason, which names the source.
    // `folderRoots` are (source name, root folder) pairs. The comparison follows the file system (links, case on Windows) as far as the
    // destination exists.
    [[nodiscard]] static std::string Refusal(const std::filesystem::path& destination,
                                             const std::vector<std::pair<std::string, std::filesystem::path>>& folderRoots);
};

} // namespace RetroManager
