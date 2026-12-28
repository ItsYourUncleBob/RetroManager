#include "Imaging/MixOutputs.h"

#include "Browser/ExportNames.h"
#include "Path.h"

namespace RetroManager
{

std::string MixOutputs::RomStem(std::string_view romPath)
{
    const std::size_t slash = romPath.find_last_of("/\\");
    std::string_view name = slash == std::string_view::npos ? romPath : romPath.substr(slash + 1);
    const std::size_t dot = name.find_last_of('.');
    if (dot != std::string_view::npos && dot > 0)
        name = name.substr(0, dot);
    return std::string(name);
}

bool MixOutputs::IsUsableName(std::string_view name)
{
    return ExportNames::IsSafe(name);
}

std::string MixOutputs::Key(std::string_view outputTag, std::string_view romStem)
{
    return std::string(outputTag) + "/" + std::string(romStem);
}

std::filesystem::path MixOutputs::GeneratedFolder(const std::filesystem::path& projectFolder)
{
    return projectFolder / "Generated";
}

std::filesystem::path MixOutputs::IndexFile(const std::filesystem::path& projectFolder, std::string_view systemId)
{
    return GeneratedFolder(projectFolder) / GenericData::Path::FromUtf8(systemId) / "MixIndex.json";
}

std::filesystem::path MixOutputs::OutputFile(const std::filesystem::path& projectFolder, std::string_view systemId, std::string_view outputTag,
                                             std::string_view romStem)
{
    return GeneratedFolder(projectFolder) / GenericData::Path::FromUtf8(systemId) / GenericData::Path::FromUtf8(outputTag) /
           GenericData::Path::FromUtf8(std::string(romStem) + ".png");
}

} // namespace RetroManager
