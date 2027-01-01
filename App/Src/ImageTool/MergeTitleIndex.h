#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "GameNames/GameTitleKey.h"

namespace RetroManager
{

// The titles of the games of one system, to find a game of the same title again (GameTitleMatcher: the same words, in any order,
// whatever the region and version tags say). Titles that name different discs, disks, sides, tapes or parts are different games.
class MergeTitleIndex
{
public:
    // `fileStem` gives the disc tags; `where` is what Find answers with.
    void Add(std::string_view title, std::string_view fileStem, const std::string& where);
    [[nodiscard]] std::optional<std::string> Find(std::string_view title, std::string_view fileStem) const;

    // "d2" for "Game (USA) (Disc 2)", "" without such a tag.
    [[nodiscard]] static std::string MediaTags(std::string_view fileStem);

private:
    struct Entry
    {
        GameTitleKey key;
        std::string tags;
        std::string where;
    };

    std::vector<Entry> m_entries;
    std::unordered_map<std::string, std::vector<std::size_t>> m_byWords;
};

} // namespace RetroManager
