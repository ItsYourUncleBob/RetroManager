#pragma once

#include <optional>
#include <string_view>

namespace RetroManager
{

// What a file of the destination is, as the manifest records it.
enum class ExportFileRole
{
    // The file a game's <path> names.
    Rom,
    // Another file of a game's ROM set: a disc of a playlist, a track of a cue sheet, a file of a folder game, the sibling folder.
    Artifact,
    // An image, video, manual or other medium of a game.
    Media,
    // A text file in a system's folder (notes that come with the system).
    Text,
    // A BIOS file (step 3).
    Bios,
    // A gamelist.xml written by the export.
    GameList,
    // The backup of a gamelist.xml the export replaced.
    Backup,
};

class ExportFileRoles
{
public:
    ExportFileRoles() = delete;

    // The name written in the manifest ("rom", "artifact", "media", "text", "bios", "gamelist", "backup").
    [[nodiscard]] static std::string_view Name(ExportFileRole role);
    [[nodiscard]] static std::optional<ExportFileRole> FromName(std::string_view name);
};

} // namespace RetroManager
