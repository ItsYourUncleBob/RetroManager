#pragma once

#include <string>
#include <utility>
#include <string_view>
#include <vector>

namespace RetroManager
{

// The --include and --exclude patterns of list and extract-tree. Paths are relative to the folder that is listed. A path is
// excluded when any exclude pattern matches it (exclude wins). With include patterns, only a path that matches one of them is
// wanted; without any, everything is. Folders are always walked into unless they are excluded, so "--include **/*.zip" finds zips at
// any depth.
class PathFilter
{
public:
    PathFilter() = default;
    PathFilter(std::vector<std::string> include, std::vector<std::string> exclude) : m_include(std::move(include)), m_exclude(std::move(exclude)) {}

    [[nodiscard]] bool IsExcluded(std::string_view relativePath) const;
    // Wanted for output: not excluded, and included when there are include patterns.
    [[nodiscard]] bool IsWanted(std::string_view relativePath) const;

private:
    std::vector<std::string> m_include;
    std::vector<std::string> m_exclude;
};

} // namespace RetroManager
