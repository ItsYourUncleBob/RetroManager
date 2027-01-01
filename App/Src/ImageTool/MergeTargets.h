#pragma once

#include <expected>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "Error.h"
#include "ImageTool/MergeUnit.h"

namespace RetroManager
{

// Where the files of a game go in the collection. A target comes from a file the user edits: it is accepted only inside
// roms/<system>, with names that are plain on this computer.
class MergeTargets
{
public:
    MergeTargets() = delete;

    // "/roms/<system>/<parts>" with '/' and nothing else: no "..", no drive, no backslash, no device name.
    [[nodiscard]] static bool IsSafe(std::string_view target, std::string_view system);

    // The target of each file of `unit` (same order) when the root goes to `rootTarget`: a start file goes exactly there and the other
    // files keep their place relative to it; the files of a folder go below it. An Error when one of them would not be safe.
    [[nodiscard]] static std::expected<std::vector<std::string>, GenericData::Error> For(const MergeUnit& unit, std::string_view rootTarget,
                                                                                         std::string_view system);

    // The local path of a safe target in the collection folder.
    [[nodiscard]] static std::filesystem::path Local(const std::filesystem::path& collection, std::string_view target);

    // True when `path` is `folder` or lies below it, links resolved as far as the path exists, without regard to ASCII case.
    [[nodiscard]] static bool IsInside(const std::filesystem::path& path, const std::filesystem::path& folder);
};

} // namespace RetroManager
