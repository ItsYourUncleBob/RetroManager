#pragma once

namespace RetroManager
{

// What is known of one file that an import may turn into a game (GameFileClassifier decides from it). A plain value: the reader and the
// planner collect it.
struct GameFileFacts
{
    // The game list names it (else the folder scan found it).
    bool listed = false;
    // The source has a game list for the system, and the source says that the list names every game (GameListIsComplete).
    bool hasList = false;
    bool listIsComplete = false;
    // The source's SkipEntriesWithoutDescription.
    bool skipWithoutDescription = false;
    bool hasDescription = false;
    // An arcade set that the MAME list calls a BIOS, a device or not runnable.
    bool nonGameSet = false;
    // Named by an .m3u, .cue or .gdi, and whether that playlist is listed too.
    bool namedByPlaylist = false;
    bool playlistListed = false;
    // Lies in the folder named after an arcade set, or is the ROM zip of a .daphne game; and whether that owner is listed too.
    bool inSetFolder = false;
    bool daphneCompanion = false;
    bool ownerListed = false;
    // A document, picture, video or save file that is not a file type of the system.
    bool nonGameFileType = false;
    // A set that a listed set depends on (parent, BIOS or device).
    bool neededByListedSet = false;
};

} // namespace RetroManager
