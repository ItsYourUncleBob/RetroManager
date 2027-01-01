#pragma once

#include <memory>
#include <string>
#include <vector>

#include "Bios/MameDependencies.h"
#include "Import/ImportListRead.h"
#include "Import/ImportProblem.h"
#include "UniqueId.h"

namespace RetroManager
{

// Everything the workers read for an import: one ImportListRead per system and source.
struct ImportReadData
{
    // [system index][source index], the indexes of the snapshot.
    std::vector<std::vector<ImportListRead>> lists;
    // Problems that are not about one list (a source that could not be opened).
    std::vector<ImportProblem> problems;
    // The MAME list of the Games Config; null when no arcade system needs it, it is not set or it cannot be read (ImportReader::ReadMame).
    std::shared_ptr<const MameDependencies> mame;
};

// A game that no source lists and whose ROM may be there under another extension.
struct ImportRelinkQuery
{
    GenericData::UniqueId gameId;
    std::string romPath;
};

// The answer: the source that has a file with the same base name, and the game's new ROM path.
struct ImportRelinkAnswer
{
    GenericData::UniqueId gameId;
    std::size_t sourceIndex = 0;
    std::string romPath;
};

} // namespace RetroManager
