#pragma once

namespace RetroManager
{

// What a file of a source is.
enum class GameFileClass
{
    Game,
    PartOfGame,
    NotAGame,
    // Imported, but nothing says that it is a game.
    Unsure
};

// Why. The order is the order of the lines in the import summary.
enum class GameFileReason
{
    // Nothing speaks against it.
    Game,
    NonGameSet,
    NamedByPlaylist,
    InSetFolder,
    DaphneCompanion,
    NonGameFileType,
    NeededBySet,
    NotInCompleteList,
    NoDescription,
    Unsure
};

// The answer of GameFileClassifier.
struct GameFileDecision
{
    GameFileClass fileClass = GameFileClass::Game;
    GameFileReason reason = GameFileReason::Game;

    // Games and unsure files are imported, parts and non-games are not.
    [[nodiscard]] bool IsImported() const { return fileClass == GameFileClass::Game || fileClass == GameFileClass::Unsure; }
};

} // namespace RetroManager
