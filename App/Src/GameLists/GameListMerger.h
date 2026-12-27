#pragma once

#include <expected>

#include "Error.h"
#include "GameLists/GameListMergeInput.h"
#include "GameLists/GameListMergeResult.h"

namespace RetroManager
{

// Merges the project's games into the gamelist.xml that is at a destination (Docs/Design/Export.md has every rule). Pure: text in, text
// out. The existing document is kept as a document, so entries and elements it holds that RetroManager does not own, comments and the
// order of the entries survive; only the elements RetroManager owns are set, new entries are appended, and entries of files an earlier
// export wrote and that are gone are removed. The output is always written the same way (two-space indent, LF, UTF-8): merging the
// same input into its own output changes nothing.
class GameListMerger
{
public:
    GameListMerger() = delete;

    // An Error when the existing text is not well-formed XML or its root is not <gameList>: it is then never overwritten.
    [[nodiscard]] static std::expected<GameListMergeResult, GenericData::Error> Merge(const GameListMergeInput& input);
};

} // namespace RetroManager
