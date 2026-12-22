#pragma once

#include <cstddef>
#include <vector>

#include "GameLists/GameListEntry.h"
#include "GameLists/GameListProblem.h"
#include "XmlNode.h"

namespace RetroManager
{

// Reads one <game> or <folder> element into a GameListEntry (used by GameListReader).
class GameListEntryReader
{
public:
    GameListEntryReader() = delete;

    // `index` is the position among the elements of its kind. Problems found are appended to `problems`.
    [[nodiscard]] static GameListEntry Read(const GenericData::XmlNode& element, std::size_t index, bool isFolder, std::vector<GameListProblem>& problems);
};

} // namespace RetroManager
