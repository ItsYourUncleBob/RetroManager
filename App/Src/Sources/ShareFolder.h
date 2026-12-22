#pragma once

#include <expected>
#include <filesystem>
#include <memory>

#include "Sources/FileSource.h"

namespace RetroManager
{

// A folder on disk that holds the share files (from the old BatoceraShareFiles; reading only; the games lists are no longer read
// here but by the game list reader through FileSource). Two layouts: "<root>/roms/<system>" (a copy of the SHARE partition) and
// "<root>/<system>" (the ROMs folder itself); the first is used when "<root>/roms" is a folder.
//
// A share path maps below the root; ".." cannot leave it, and a part that is not a plain name on this platform (a backslash, a colon
// or a NUL byte) makes the path invalid (an Error). The platform's own rules apply to the rest: on Windows names are not case
// sensitive, in an ext4 image they are. Symbolic links are followed by the operating system.
//
// The object holds only the root path, so it is safe for any number of threads.
class ShareFolder : public FileSource
{
public:
    // The folder must exist.
    static std::expected<std::unique_ptr<ShareFolder>, GenericData::Error> Open(const std::filesystem::path& root);

    const std::filesystem::path& Root() const { return m_root; }
    // True for the layout "<root>/roms/<system>".
    bool HasRomsFolder() const { return m_hasRomsFolder; }

    std::string Describe() const override;
    std::string SystemDirectory(std::string_view systemId) const override;
    std::expected<FileEntry, GenericData::Error> Stat(std::string_view sharePath) const override;
    std::expected<std::vector<FileEntry>, GenericData::Error> ListDirectory(std::string_view sharePath) const override;
    std::expected<std::unique_ptr<GenericData::IReadSource>, GenericData::Error> OpenFile(std::string_view sharePath) const override;

private:
    ShareFolder() = default;

    // The local path of a share path.
    std::expected<std::filesystem::path, GenericData::Error> LocalPath(std::string_view sharePath) const;

    std::filesystem::path m_root;
    bool m_hasRomsFolder = false;
};

} // namespace RetroManager
