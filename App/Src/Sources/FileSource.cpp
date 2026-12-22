#include "Sources/FileSource.h"

#include <algorithm>
#include <array>
#include <format>
#include <unordered_set>

#include "Sources/MemoryByteSink.h"
#include "Sources/SharePath.h"

namespace RetroManager
{

using GenericData::Error;

bool FileSource::Exists(std::string_view sharePath) const
{
    const std::expected<FileEntry, Error> entry = Stat(sharePath);
    return entry && entry->kind != FileKind::Missing;
}

bool FileSource::IsFile(std::string_view sharePath) const
{
    const std::expected<FileEntry, Error> entry = Stat(sharePath);
    return entry && entry->kind == FileKind::File;
}

bool FileSource::IsDirectory(std::string_view sharePath) const
{
    const std::expected<FileEntry, Error> entry = Stat(sharePath);
    return entry && entry->kind == FileKind::Directory;
}

std::int64_t FileSource::FileSize(std::string_view sharePath) const
{
    const std::expected<FileEntry, Error> entry = Stat(sharePath);
    if (!entry || entry->kind != FileKind::File)
        return -1;
    return static_cast<std::int64_t>(entry->size);
}

std::string FileSource::ResolveSharePath(std::string_view systemId, std::string_view mediaRelativePath) const
{
    return SharePath::Join(SystemDirectory(systemId), mediaRelativePath);
}

std::expected<std::vector<std::byte>, Error> FileSource::ReadFile(std::string_view sharePath, std::uint64_t maxBytes) const
{
    std::expected<std::unique_ptr<GenericData::IReadSource>, Error> file = OpenFile(sharePath);
    if (!file)
        return std::unexpected(file.error());
    const std::uint64_t size = (*file)->Size();
    if (size > maxBytes)
        return std::unexpected(Error(std::format("'{}' is {} bytes, more than the limit of {} bytes for reading a file into memory; stream it instead", sharePath, size, maxBytes)));
    std::vector<std::byte> bytes(static_cast<std::size_t>(size));
    std::expected<std::size_t, Error> read = (*file)->Read(0, bytes);
    if (!read)
        return std::unexpected(read.error().WithContext(std::format("reading '{}'", sharePath)));
    if (*read != bytes.size())
        return std::unexpected(Error(std::format("reading '{}': got {} of {} bytes", sharePath, *read, bytes.size())));
    return bytes;
}

std::expected<std::uint64_t, Error> FileSource::CopyFileTo(std::string_view sharePath, GenericData::IByteSink& sink, std::size_t blockSize, const std::atomic<bool>* cancel) const
{
    if (blockSize == 0)
        return std::unexpected(Error("the block size for copying a file must be greater than 0"));
    std::expected<std::unique_ptr<GenericData::IReadSource>, Error> file = OpenFile(sharePath);
    if (!file)
        return std::unexpected(file.error());
    const std::uint64_t size = (*file)->Size();
    std::vector<std::byte> block(static_cast<std::size_t>(std::min<std::uint64_t>(blockSize, size)));
    std::uint64_t done = 0;
    while (done < size)
    {
        if (cancel != nullptr && cancel->load())
            return std::unexpected(Error(std::format("copying '{}' was cancelled after {} of {} bytes", sharePath, done, size)));
        const std::size_t want = static_cast<std::size_t>(std::min<std::uint64_t>(block.size(), size - done));
        std::expected<std::size_t, Error> read = (*file)->Read(done, std::span<std::byte>(block.data(), want));
        if (!read)
            return std::unexpected(read.error().WithContext(std::format("reading '{}' at offset {}", sharePath, done)));
        if (*read != want)
            return std::unexpected(Error(std::format("reading '{}' at offset {}: got {} of {} bytes", sharePath, done, *read, want)));
        if (std::expected<void, Error> written = sink.Write(std::span<const std::byte>(block.data(), want)); !written)
            return std::unexpected(written.error());
        done += want;
    }
    return done;
}

namespace
{

// Extensions of files that are never a ROM (images, text, saves, ...), lower case without the dot.
bool IsNonRomExtension(const std::string& extension)
{
    static const std::unordered_set<std::string> NonRom = {
        "txt", "xml", "json", "yml", "yaml", "png", "jpg", "jpeg", "gif", "bmp", "webp", "svg", "mp4", "avi", "mkv", "mov", "webm",
        "mp3", "ogg", "wav", "flac", "pdf", "srm", "sav", "state", "cfg", "ini", "log", "nfo", "dat", "db", "bak", "old", "tmp",
        "sbi", "ips", "bps", "ups", "md5", "sha1", "url", "lnk"};
    return NonRom.contains(extension);
}

std::string Lower(std::string_view text)
{
    std::string result(text);
    for (char& c : result)
    {
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    }
    return result;
}

} // namespace

std::string FileSource::FindFileByBaseName(std::string_view systemId, std::string_view relativePath) const
{
    const std::string full = ResolveSharePath(systemId, relativePath);
    const std::string directory = SharePath::Parent(full);
    const std::string fileName = SharePath::FileName(full);
    const std::size_t lastDot = fileName.rfind('.');
    const std::string targetBase = Lower(lastDot == std::string::npos ? fileName : fileName.substr(0, lastDot));

    const std::expected<std::vector<FileEntry>, Error> entries = ListDirectory(directory);
    if (!entries)
        return {};

    std::vector<std::string> survivors;
    for (const FileEntry& entry : *entries)
    {
        const std::size_t dot = entry.name.rfind('.');
        if (dot == std::string::npos || Lower(entry.name.substr(0, dot)) != targetBase)
            continue;
        if (Lower(entry.name) == Lower(fileName) || entry.kind == FileKind::Directory)
            continue;
        if (IsNonRomExtension(Lower(entry.name.substr(dot + 1))))
            continue;
        survivors.push_back(entry.name);
    }
    if (survivors.empty())
        return {};

    static constexpr std::array<std::string_view, 5> Preferred = {"m3u", "cue", "chd", "iso", "pbp"};
    for (const std::string_view extension : Preferred)
    {
        for (const std::string& candidate : survivors)
        {
            if (Lower(candidate.substr(candidate.rfind('.') + 1)) == extension)
                return SharePath::Join(directory, candidate);
        }
    }
    std::ranges::sort(survivors, [](const std::string& a, const std::string& b) { return Lower(a) < Lower(b); });
    return SharePath::Join(directory, survivors.front());
}

} // namespace RetroManager
