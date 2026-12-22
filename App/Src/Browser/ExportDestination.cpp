#include "Browser/ExportDestination.h"

#include <format>
#include <system_error>

#include "Path.h"

namespace RetroManager
{

std::string ExportDestination::Refusal(const std::filesystem::path& destination,
                                       const std::vector<std::pair<std::string, std::filesystem::path>>& folderRoots)
{
    for (const auto& [name, root] : folderRoots)
    {
        std::error_code ec;
        if (root.empty() || !std::filesystem::exists(root, ec))
            continue;
        // Walk up from the destination: the first part that exists and is the root (or a place below it) decides.
        std::filesystem::path walk = std::filesystem::absolute(destination, ec).lexically_normal();
        for (int guard = 0; guard < 256 && !walk.empty(); ++guard)
        {
            std::error_code existsError;
            if (std::filesystem::exists(walk, existsError))
            {
                std::error_code sameError;
                if (std::filesystem::equivalent(walk, root, sameError))
                {
                    return std::format("'{}' is inside the folder source '{}': exports never write into a source of the project", GenericData::Path::ToUtf8(destination), name);
                }
            }
            const std::filesystem::path parent = walk.parent_path();
            if (parent == walk)
                break;
            walk = parent;
        }
    }
    return {};
}

} // namespace RetroManager
