#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "Error.h"
#include "Sources/ByteSink.h"
#include "Sources/CancelCheck.h"
#include "Sources/ContentSource.h"
#include "Sources/FileEntry.h"

namespace RetroManager
{

// One interface over a disk image and a folder (from the old BatoceraFileSource): files addressed by share path ("/roms/snes/x.zip",
// see SharePath), read only. DiskImage and ShareFolder implement it; import, game list reading and the image browser use only this.
//
// Nothing here writes to the source. (The old CopyFileInto, which staged files into an image being built, is not ported.)
//
// Threads: a source is opened once and is read-only afterwards. Every method is const and may be called from any number of threads
// at once, on the source and on the ContentSource objects it made. Reads of one image file are serialised inside it (one file
// handle), so for throughput a worker may open its own DiskImage of the same file, which is cheap. A source must not be destroyed
// while another thread uses it or a ContentSource made from it.
//
// Errors: a path that does not exist is not an Error; Stat answers with FileKind::Missing and the bool questions with false. An
// Error means something went wrong while reading: damaged or truncated image, unreadable disk, an invalid path, a listing of
// something that is not a directory.
class FileSource
{
public:
    virtual ~FileSource() = default;

    // The image or folder as shown in messages.
    virtual std::string Describe() const = 0;

    // The share directory of a system: "/roms/snes". A folder whose layout is "<root>/<system>" answers "/snes".
    virtual std::string SystemDirectory(std::string_view systemId) const { return "/roms/" + std::string(systemId); }

    // What is at the path, after following symbolic links (isSymlink and linkState say if there was one on the last part).
    virtual std::expected<FileEntry, GenericData::Error> Stat(std::string_view sharePath) const = 0;

    // The entries of a directory sorted by name (bytes), without "." and "..". Symbolic links appear with the kind and size of their
    // target and isSymlink set; one that does not resolve has kind Missing and its linkState says why.
    virtual std::expected<std::vector<FileEntry>, GenericData::Error> ListDirectory(std::string_view sharePath) const = 0;

    // Opens a regular file for random-access reads.
    virtual std::expected<std::unique_ptr<ContentSource>, GenericData::Error> OpenFile(std::string_view sharePath) const = 0;

    // The questions the importer asks most; a damaged image answers false (use Stat to see the Error).
    bool Exists(std::string_view sharePath) const;
    bool IsFile(std::string_view sharePath) const;
    bool IsDirectory(std::string_view sharePath) const;
    // The size of a file, or -1 when there is no file at the path.
    std::int64_t FileSize(std::string_view sharePath) const;

    // "/roms/snes" + "./images/a.png" gives "/roms/snes/images/a.png" (the old ResolveSharePath).
    std::string ResolveSharePath(std::string_view systemId, std::string_view mediaRelativePath) const;

    // The whole file in memory. A file larger than maxBytes is an Error (nothing is read): large files are streamed with CopyFileTo.
    std::expected<std::vector<std::byte>, GenericData::Error> ReadFile(std::string_view sharePath, std::uint64_t maxBytes = DefaultMaxReadBytes) const;

    // Streams the file to `sink` in blocks of `blockSize` bytes (the last one shorter), whatever its size, and returns the number of
    // bytes written. `cancel` (may be null) is asked before each block; a cancelled copy is an Error saying so, and the blocks
    // delivered until then stay delivered. The sink's own Error stops the copy and is returned.
    std::expected<std::uint64_t, GenericData::Error> CopyFileTo(std::string_view sharePath, ByteSink& sink, std::size_t blockSize = DefaultBlockSize,
                                                                const CancelCheck* cancel = nullptr) const;

    // A file beside `relativePath` (relative to the system directory) with the same base name and another extension, for a ROM
    // whose recorded name still has an older container format ("Game (USA).pbp" when the collection now has "Game (USA).chd").
    // Returns the share path, or an empty string when there is none or on any error. Directories and non-ROM files (images, text,
    // saves ...) are never returned; .m3u, .cue, .chd, .iso, .pbp are preferred in that order, then the first by name. Lists the
    // directory on each call; a caller that asks often keeps its own cache.
    std::string FindFileByBaseName(std::string_view systemId, std::string_view relativePath) const;

    static constexpr std::uint64_t DefaultMaxReadBytes = 256ull * 1024 * 1024;
    static constexpr std::size_t DefaultBlockSize = 1024 * 1024;
};

} // namespace RetroManager
