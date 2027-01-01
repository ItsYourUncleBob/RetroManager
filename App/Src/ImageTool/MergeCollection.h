#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "ImageTool/MergeOfficialList.h"
#include "ImageTool/MergeScummVmIndex.h"
#include "ImageTool/MergeTitleIndex.h"
#include "Sources/FileSource.h"
#include "Systems/RetroSystemInfo.h"

namespace RetroManager
{

// What the collection has of one system: the checksums its game list gives for files that are there, and the titles of the listed
// games and of the game files no list names, which games of the official lists these files are, and the ScummVM ids of its start
// files. Read only.
class MergeCollection
{
public:
    // Returns what could not be read.
    std::vector<std::string> Load(const FileSource& folder, const RetroSystemInfo& system, const MergeOfficialList& official);

    // The file (share path) whose list entry has this checksum.
    [[nodiscard]] std::optional<std::string> FindContent(const std::string& md5, const std::string& crc32) const;
    const MergeTitleIndex& Titles() const { return m_titles; }
    // A file that is a version of the game (MergeOfficialTitle::Game).
    [[nodiscard]] std::optional<std::string> FindGame(const std::string& game) const;
    const MergeScummVmIndex& ScummVmIds() const { return m_scummVmIds; }

private:
    void AddTitle(std::string_view name, const std::string& path);
    // Notes the game of a file: that of the list's title with its content, else with its name. `content` may be null.
    void AddGame(const MergeOfficialList& official, const std::string& path, const GenericData::HashResult* content);

    std::unordered_map<std::string, std::string> m_byMd5;
    std::unordered_map<std::string, std::string> m_byCrc32;
    MergeTitleIndex m_titles;
    // By the game's name in lower case.
    std::unordered_map<std::string, std::string> m_games;
    MergeScummVmIndex m_scummVmIds;
};

} // namespace RetroManager
