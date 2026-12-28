#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace RetroManager
{

// Where the generated pictures of mixes are: `<project folder>/Generated/<system id>/<output tag>/<rom stem>.png`, the tags of a system in
// `<project folder>/Generated/<system id>/MixIndex.json`. Names only; nothing here touches the file system.
class MixOutputs
{
public:
    MixOutputs() = delete;

    // The ROM file name without its folders and its last extension ("./sub/Game (USA).zip" is "Game (USA)"); empty when there is none.
    [[nodiscard]] static std::string RomStem(std::string_view romPath);
    // Whether a name (an output tag or a rom stem) may be a folder or file name here: the rule of the exporter (ExportNames::IsSafe), so a tag with
    // a path separator is refused.
    [[nodiscard]] static bool IsUsableName(std::string_view name);
    // "<output tag>/<rom stem>": the key of the index.
    [[nodiscard]] static std::string Key(std::string_view outputTag, std::string_view romStem);
    [[nodiscard]] static std::filesystem::path GeneratedFolder(const std::filesystem::path& projectFolder);
    [[nodiscard]] static std::filesystem::path IndexFile(const std::filesystem::path& projectFolder, std::string_view systemId);
    [[nodiscard]] static std::filesystem::path OutputFile(const std::filesystem::path& projectFolder, std::string_view systemId, std::string_view outputTag,
                                                          std::string_view romStem);
};

} // namespace RetroManager
