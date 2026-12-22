#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace RetroManager
{

// Where the ROM index of a source is kept.
//
// A folder source prefers "<source root>/.retromanager/RomIndex.json", so that the index travels with the collection. When the folder
// cannot be written (read-only share, a file in the way, no rights), or the source is a disk image, or the application setting turns
// writing into sources off, the index is "<project folder>/.retromanager/RomIndex/<id of the source>.json". Nothing else decides this.
class RomIndexLocation
{
public:
    // The place the index of a source is kept, and why.
    struct Choice
    {
        std::filesystem::path file;
        // True when `file` is inside the source.
        bool inSource = false;
        // Why the project folder was used, empty when the source is: "disk image", "writing into sources is turned off", "the source
        // folder cannot be written".
        std::string reason;
    };

    // `mayWriteIntoSource` false (an application setting) never writes into a source.
    explicit RomIndexLocation(bool mayWriteIntoSource = true) : m_mayWriteIntoSource(mayWriteIntoSource) {}

    bool MayWriteIntoSource() const { return m_mayWriteIntoSource; }
    void SetMayWriteIntoSource(bool value) { m_mayWriteIntoSource = value; }

    // For a folder source. Probes the folder (see CanWriteFolder); the probe leaves nothing behind.
    [[nodiscard]] Choice ForFolderSource(const std::filesystem::path& sourceRoot, const std::filesystem::path& projectFolder, std::string_view sourceId) const;
    // For a disk image: always beside the project.
    [[nodiscard]] Choice ForImageSource(const std::filesystem::path& projectFolder, std::string_view sourceId) const;

    // The file in the project folder for a source id (made safe as a file name: anything but letters, digits, '-', '_' and '.'
    // becomes '_').
    [[nodiscard]] static std::filesystem::path ProjectIndexFile(const std::filesystem::path& projectFolder, std::string_view sourceId);
    // The file in a folder source.
    [[nodiscard]] static std::filesystem::path SourceIndexFile(const std::filesystem::path& sourceRoot);

    // True when a file can be created in "<root>/.retromanager". Creates a small file there and removes it again, and removes the
    // folder too if the probe created it, so a probe leaves no trace.
    [[nodiscard]] static bool CanWriteFolder(const std::filesystem::path& sourceRoot);

private:
    bool m_mayWriteIntoSource;
};

} // namespace RetroManager
