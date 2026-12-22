#pragma once

#include <cstdint>
#include <expected>
#include <string>
#include <string_view>
#include <vector>

#include "Error.h"
#include "Sources/Ext4PathResult.h"

namespace RetroManager
{

class Ext4FileSystem;

// Looks a path up in an Ext4FileSystem and follows symbolic links (Ext4FileSystem::ResolvePath calls it). Links are followed inside
// the one file system: relative ones from the directory that holds the link, absolute ones from the root (after removing the
// file system's mount point). Links nested deeper than MaxLinkDepth, more than MaxLinkCount links in one lookup, and a link met again
// while it is being followed are reported in the result, not skipped and not followed forever.
class Ext4PathResolver
{
public:
    static constexpr int MaxLinkDepth = 8;
    static constexpr int MaxLinkCount = 40;

    static std::expected<Ext4PathResult, GenericData::Error> Resolve(const Ext4FileSystem& fs, std::string_view path, bool followFinalLink);

private:
    // A directory (or at the end the target) on the way from the root.
    struct Step
    {
        std::uint32_t inode = 0;
        std::string name;
    };

    explicit Ext4PathResolver(const Ext4FileSystem& fs) : m_fs(fs) {}

    // Walks `components` starting at the end of `stack` and leaves the stack at the target. `depth` is the number of links being
    // followed around this walk.
    std::expected<Ext4PathStatus, GenericData::Error> Walk(std::vector<Step>& stack, const std::vector<std::string>& components,
                                                           bool followFinalLink, int depth, Ext4PathResult* topLevel);

    static std::vector<std::string> Split(std::string_view path);

    const Ext4FileSystem& m_fs;
    // The links being followed, outermost first.
    std::vector<std::uint32_t> m_activeLinks;
    int m_linksFollowed = 0;
};

} // namespace RetroManager
