#pragma once

namespace RetroManager
{

// What happened to one system's game list.
enum class SourceGameListOutcome
{
    // gamelist.xml was written.
    Written,
    // Nothing was written, and the reason is in the result (a folder that does not exist, a file that cannot be replaced, ...).
    Skipped,
    // The job was cancelled before this system.
    Cancelled
};

// What happened to the gamelist.xml that was in the folder.
enum class SourceGameListBackup
{
    // There was none.
    NoOriginal,
    // The original was copied to gamelist.xml.bak.
    Made,
    // gamelist.xml.bak was there already: the first original is never lost, so it was left as it is.
    Kept
};

} // namespace RetroManager
