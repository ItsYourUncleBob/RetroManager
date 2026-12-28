#pragma once

#include <string>
#include <string_view>

namespace RetroManager
{

// The media name of a game: what its media files are called, below the folder of their tag. It is the ROM path below the system folder without
// its last extension, subfolders kept, with '/' separators ("./sub/Game (USA).zip" is "sub/Game (USA)"), so that two ROMs of one name in two
// subfolders have two media names. The export names its published media with it (`roms/<system>/media/<tag>/<media name>.<ext>`); anything else
// that names a file after a game (generated pictures of mixes, later) uses the same class, so that they cannot disagree.
class MediaName
{
public:
    MediaName() = delete;

    // The media name of a ROM path as a game or a game list records it (leading "./" or "/" and backslashes are accepted); empty when there is
    // none (no path, or one that leaves the system's folder).
    [[nodiscard]] static std::string Of(std::string_view romPath);
    // Whether a media name may be used for files: every part between the '/' is a plain file name (ExportNames::IsSafe).
    [[nodiscard]] static bool IsUsable(std::string_view mediaName);
};

} // namespace RetroManager
