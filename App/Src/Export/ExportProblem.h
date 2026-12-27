#pragma once

#include <string>

namespace RetroManager
{

enum class ExportProblemKind
{
    // A source could not be opened or read; nothing is removed from the destination while that is so.
    SourceUnavailable,
    // A file a game, its media or a playlist names is not in any source.
    MissingInSource,
    // Two wanted files from different places have the same path at the destination (or paths that differ only in case).
    DuplicateDestination,
    // A wanted path cannot be stored at the destination (a name Windows cannot hold, a path that leaves the folder).
    InvalidPath,
    // A file is in the way at the destination and RetroManager did not write it (or it changed since): it was left alone.
    Conflict,
    // A file RetroManager wrote was changed at the destination and is no longer wanted: it is kept.
    ChangedAtDestination,
    // The destination's gamelist.xml cannot be read as XML: it is not overwritten.
    GameListUnreadable,
    // A system with included games has a BIOS list entry and none of its files is in a source, or an arcade dependency set a game needs is in
    // no source. Rare and meaningful: serious.
    MissingBios,
    // BIOS files cannot be planned for arcade games (MameListXmlPath not set or not usable). Shown with the problems, but it does not make
    // Cancel the default.
    BiosSetup,
    // Anything else worth telling.
    Note,
};

// Something the export found that the user should hear about.
struct ExportProblem
{
    ExportProblemKind kind = ExportProblemKind::Note;
    // The folder name of the system; empty when it is not about one.
    std::string system;
    // The name of the game the problem is about, when it is about one.
    std::string game;
    // The path at the destination, when it is about one.
    std::string path;
    std::string message;
    // True when the export is to be reported as failed because of it (a game list that could not be written).
    bool isFailure = false;

    [[nodiscard]] std::string Text() const
    {
        std::string text;
        if (!system.empty())
            text += system + ": ";
        if (!game.empty())
            text += game + ": ";
        if (!path.empty())
            text += path + ": ";
        return text + message;
    }
};

} // namespace RetroManager
