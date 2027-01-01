#pragma once

#include <expected>
#include <string>
#include <string_view>

#include "Error.h"
#include "ImageTool/MergeUnit.h"
#include "Sources/FileSource.h"

namespace RetroManager
{

// Collects the files of one game: an .m3u, .cue or .gdi with the files it names (nested too), a ScummVM start file with its folder
// (the folder with its stem beside it, else the sub-folder it lies in), a folder with everything below it, else the file alone.
// Links to files are followed; links to folders and files outside the system's folder count as missing.
class MergeUnitBuilder
{
public:
    MergeUnitBuilder() = delete;

    // `systemDirectory` is "/roms/<system>"; `root` lies below it. An Error when the root is not there or a folder cannot be read.
    [[nodiscard]] static std::expected<MergeUnit, GenericData::Error> Build(const FileSource& source, std::string_view systemDirectory,
                                                                            const std::string& root);
};

} // namespace RetroManager
