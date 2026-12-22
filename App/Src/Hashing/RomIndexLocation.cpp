#include "Hashing/RomIndexLocation.h"

#include <fstream>
#include <system_error>

#include "Path.h"

namespace RetroManager
{

namespace fs = std::filesystem;

fs::path RomIndexLocation::SourceIndexFile(const fs::path& sourceRoot)
{
    return sourceRoot / ".retromanager" / "RomIndex.json";
}

fs::path RomIndexLocation::ProjectIndexFile(const fs::path& projectFolder, std::string_view sourceId)
{
    std::string name;
    for (const char c : sourceId)
    {
        const bool plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.';
        name += plain ? c : '_';
    }
    if (name.empty() || name == "." || name == "..")
        name = "Source";
    return projectFolder / ".retromanager" / "RomIndex" / GenericData::Path::FromUtf8(name + ".json");
}

bool RomIndexLocation::CanWriteFolder(const fs::path& sourceRoot)
{
    std::error_code code;
    const fs::path folder = sourceRoot / ".retromanager";
    const bool existed = fs::exists(folder, code);
    if (!existed)
    {
        fs::create_directory(folder, code);
        if (code)
            return false;
    }
    else if (!fs::is_directory(folder, code))
        return false;

    const fs::path probe = folder / ".probe.tmp";
    bool canWrite = false;
    {
        std::ofstream file(probe, std::ios::binary | std::ios::trunc);
        canWrite = file.is_open() && file.write("x", 1).good();
    }
    fs::remove(probe, code);
    if (!existed)
        fs::remove(folder, code);
    return canWrite;
}

RomIndexLocation::Choice RomIndexLocation::ForImageSource(const fs::path& projectFolder, std::string_view sourceId) const
{
    Choice choice;
    choice.file = ProjectIndexFile(projectFolder, sourceId);
    choice.reason = "disk image";
    return choice;
}

RomIndexLocation::Choice RomIndexLocation::ForFolderSource(const fs::path& sourceRoot, const fs::path& projectFolder, std::string_view sourceId) const
{
    Choice choice;
    if (!m_mayWriteIntoSource)
        choice.reason = "writing into sources is turned off";
    else if (!CanWriteFolder(sourceRoot))
        choice.reason = "the source folder cannot be written";
    else
    {
        choice.file = SourceIndexFile(sourceRoot);
        choice.inSource = true;
        return choice;
    }
    choice.file = ProjectIndexFile(projectFolder, sourceId);
    return choice;
}

} // namespace RetroManager
