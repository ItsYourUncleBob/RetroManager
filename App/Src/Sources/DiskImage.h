#pragma once

#include <expected>
#include <filesystem>
#include <memory>
#include <optional>

#include "Sources/Ext4FileSystem.h"
#include "Sources/FileSource.h"
#include "Sources/GptTable.h"
#include "Sources/ImageFile.h"
#include "Sources/ImageRegion.h"

namespace RetroManager
{

// A disk image of a Batocera-style system, opened read only (from the old BatoceraDiskImage, its reading paths only: saving, staging,
// size estimates and etching are not ported). The image has a GPT with a FAT32 BOOT partition and an ext4 SHARE partition; the SHARE
// partition is what the FileSource methods show. The old class also read the games lists on opening; that now belongs to the game
// list reader, which uses this as a FileSource. The old class never looked inside the BOOT partition (it only copied it) and neither
// does this one: BootRegion gives its bytes.
//
// Open reads the GPT and the ext4 superblock and group table, which is all it keeps in memory: directories are read when asked for
// (a lazy tree is just ListDirectory calls). Thread rules are those of FileSource: one DiskImage can be used from several threads at
// once, and opening the same file again gives an independent object with its own file handle.
class DiskImage : public FileSource
{
public:
    // Opens the image file, reads the GPT and mounts the first Linux file system partition. An Error says which step failed.
    static std::expected<std::unique_ptr<DiskImage>, GenericData::Error> Open(const std::filesystem::path& imagePath);

    const std::filesystem::path& ImagePath() const { return m_file->Path(); }
    std::uint64_t ImageSize() const { return m_file->Size(); }
    const GptTable& Gpt() const { return m_gpt; }
    const GptPartition& SharePartition() const { return *m_gpt.SharePartition(); }
    const Ext4FileSystem& Share() const { return *m_share; }

    // The bytes of a partition (checked to lie inside the file), e.g. the BOOT partition of the table; an Error when it does not.
    std::expected<ImageRegion, GenericData::Error> PartitionRegion(const GptPartition& partition) const;

    // Where Batocera mounts the SHARE partition; absolute symbolic links below it are followed inside the image.
    static constexpr const char* ShareMountPoint = "/userdata";

    std::string Describe() const override;
    std::expected<FileEntry, GenericData::Error> Stat(std::string_view sharePath) const override;
    std::expected<std::vector<FileEntry>, GenericData::Error> ListDirectory(std::string_view sharePath) const override;
    std::expected<std::unique_ptr<GenericData::IReadSource>, GenericData::Error> OpenFile(std::string_view sharePath) const override;

private:
    DiskImage() = default;

    // The entry for a resolved path; `name` is the entry's own name.
    FileEntry MakeEntry(std::string name, const Ext4PathResult& result) const;

    std::unique_ptr<ImageFile> m_file;
    GptTable m_gpt;
    std::unique_ptr<Ext4FileSystem> m_share;
};

} // namespace RetroManager
