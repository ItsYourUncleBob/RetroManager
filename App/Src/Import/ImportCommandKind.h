#pragma once

#include <string_view>

namespace RetroManager
{

// The five import commands (the old BatoceraManager slots), plus their text for undo entries and the log.
enum class ImportCommandKind
{
    // All systems: create the missing games, update the existing ones, exclude the games no qualifying source has.
    ImportData,
    // One system: only adds the games that are not in the project yet.
    ImportNewGames,
    // One system: excludes the games no ROM source lists.
    PruneMissingGames,
    // Selected games, one system or all: resolves the media again from the metadata sources.
    UpdateMetadata,
    // Takes the game id (the id attribute of <game>) from the sources' game lists and changes nothing else.
    ImportGameIds,
};

// The name shown in the undo entry and the log ("Import Data").
[[nodiscard]] constexpr std::string_view ImportCommandName(ImportCommandKind kind)
{
    switch (kind)
    {
    case ImportCommandKind::ImportData: return "Import Data";
    case ImportCommandKind::ImportNewGames: return "Import New Games";
    case ImportCommandKind::PruneMissingGames: return "Prune Missing Games";
    case ImportCommandKind::UpdateMetadata: return "Update Metadata";
    case ImportCommandKind::ImportGameIds: return "Import Game IDs";
    }
    return "Import";
}

} // namespace RetroManager
