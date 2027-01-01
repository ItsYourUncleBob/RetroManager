#include "Import/GameFileClassifier.h"

#include <algorithm>
#include <array>

#include "StringUtil.h"

namespace RetroManager
{

GameFileDecision GameFileClassifier::Classify(const GameFileFacts& facts)
{
    // 1. An arcade set that is no game.
    if (facts.nonGameSet)
        return {GameFileClass::NotAGame, GameFileReason::NonGameSet};
    // 2. A disc or track of a playlist. A listed entry only when the playlist is listed too: else the list says it is a game.
    if (facts.namedByPlaylist && (!facts.listed || facts.playlistListed))
        return {GameFileClass::PartOfGame, GameFileReason::NamedByPlaylist};
    // 3. A companion file, under the same condition.
    if ((facts.inSetFolder || facts.daphneCompanion) && (!facts.listed || facts.ownerListed))
        return {GameFileClass::PartOfGame, facts.inSetFolder ? GameFileReason::InSetFolder : GameFileReason::DaphneCompanion};
    // 4. A file type that cannot be a game.
    if (facts.nonGameFileType)
        return {GameFileClass::NotAGame, GameFileReason::NonGameFileType};
    // 5. A parent, BIOS or device set of a listed game.
    if (!facts.listed && facts.neededByListedSet)
        return {GameFileClass::NotAGame, GameFileReason::NeededBySet};
    // 6. A complete list decides, except that the user may still ask for entries without a description to be skipped.
    if (facts.listIsComplete && facts.hasList)
    {
        if (!facts.listed)
            return {GameFileClass::NotAGame, GameFileReason::NotInCompleteList};
        if (facts.hasDescription || !facts.skipWithoutDescription)
            return {GameFileClass::Game, GameFileReason::Game};
    }
    // 7. A listed entry without a description.
    if (facts.listed && !facts.hasDescription)
    {
        if (facts.skipWithoutDescription)
            return {GameFileClass::NotAGame, GameFileReason::NoDescription};
        return {GameFileClass::Unsure, GameFileReason::Unsure};
    }
    return {GameFileClass::Game, GameFileReason::Game};
}

std::string_view GameFileClassifier::ReasonText(GameFileReason reason)
{
    switch (reason)
    {
    case GameFileReason::Game: return "a game";
    case GameFileReason::NonGameSet: return "a BIOS, a device or not runnable in the MAME list";
    case GameFileReason::NamedByPlaylist: return "named by a playlist or track list (.m3u, .cue, .gdi)";
    case GameFileReason::InSetFolder: return "in the folder of an arcade set";
    case GameFileReason::DaphneCompanion: return "the ROM zip of a .daphne game";
    case GameFileReason::NonGameFileType: return "a document, picture, video or save file";
    case GameFileReason::NeededBySet: return "a set that a listed game needs";
    case GameFileReason::NotInCompleteList: return "not in the game list, which is marked complete";
    case GameFileReason::NoDescription: return "no description";
    case GameFileReason::Unsure: return "unsure: no description";
    }
    return "unknown";
}

bool GameFileClassifier::IsNonGameFileType(std::string_view path, const std::vector<std::string>& systemExtensions)
{
    // ".md" is not here: it is a Mega Drive ROM.
    static constexpr std::array<std::string_view, 48> Types = {
        // documents
        ".txt", ".pdf", ".doc", ".docx", ".rtf", ".odt", ".htm", ".html", ".nfo", ".diz",
        // pictures
        ".png", ".jpg", ".jpeg", ".gif", ".bmp", ".tif", ".tiff", ".webp", ".svg", ".ico",
        // videos
        ".mp4", ".m4v", ".mkv", ".avi", ".mov", ".wmv", ".webm", ".mpg", ".mpeg", ".flv", ".ogv",
        // saves, save states and memory cards
        ".srm", ".sav", ".sa1", ".dsv", ".eep", ".sra", ".fla", ".mpk", ".rtc", ".mcr", ".mcd", ".gme", ".gci", ".nvr", ".nv", ".state", ".auto"};

    const std::size_t slash = path.find_last_of("/\\");
    const std::string_view name = slash == std::string_view::npos ? path : path.substr(slash + 1);
    const std::size_t dot = name.find_last_of('.');
    if (dot == std::string_view::npos || dot == 0)
        return false;
    const std::string extension = GenericData::StringUtil::ToLowerAscii(name.substr(dot));
    if (std::ranges::find(systemExtensions, extension) != systemExtensions.end())
        return false;
    if (std::ranges::find(Types, std::string_view(extension)) != Types.end())
        return true;
    // Numbered save states: ".state1", ".state12".
    return extension.starts_with(".state") && extension.find_first_not_of("0123456789", 6) == std::string::npos;
}

} // namespace RetroManager
