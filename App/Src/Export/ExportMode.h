#pragma once

namespace RetroManager
{

// What an export run does (plan 5.4, stage 5). Whatever the mode, a file is only ever removed or replaced when the destination's manifest says
// RetroManager wrote it, and the destination's own flags (ExportRoms, ExportMedia, ...) narrow it further.
enum class ExportMode
{
    // Export Data: every wanted file is checked against the destination (a listing of the system folders is read once); adds, replaces
    // and removes.
    Everything,
    // Export New Data: the same files, but a file the manifest records with the size and time the source still has is trusted without
    // looking at the destination (so a file the user deleted on the device is not put back). Fast on a slow share.
    ChangesOnly,
    // Export Metadata Only: game lists and media; ROM files are not touched.
    MetadataOnly,
    // Export Gamelists: the game lists only.
    GamelistsOnly,
};

} // namespace RetroManager
