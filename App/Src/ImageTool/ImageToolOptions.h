#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace RetroManager
{

enum class ImageToolCommand
{
    Help,
    Version,
    Partitions,
    List,
    Hash,
    Cat,
    Extract,
    ExtractTree,
    MergePlan,
    MergeApply,
};

// The parsed command line (ImageToolArguments).
struct ImageToolOptions
{
    ImageToolCommand command = ImageToolCommand::Help;
    // UTF-8, as given.
    std::string image;
    // Share paths (or the folder of extract-tree, or the folder of list), as given. "-" is not in this list: see `fromStdin`.
    std::vector<std::string> paths;
    std::string fromListFile;
    bool fromStdin = false;
    std::string to;
    bool recursive = false;
    bool flat = false;
    int strip = 0;
    bool raw = false;
    bool quiet = false;
    std::vector<std::string> include;
    std::vector<std::string> exclude;
    // merge-plan and merge-apply: the collection folder; the plan file (--out, or the first argument of merge-apply).
    std::string collection;
    std::string plan;
    std::string lists;
    std::vector<std::string> systems;
    bool dryRun = false;
};

} // namespace RetroManager
