#include "Sources/ShareFolder.h"

#include <algorithm>
#include <chrono>
#include <format>
#include <system_error>

#include "Path.h"
#include "Sources/LocalFileContentSource.h"
#include "Sources/SharePath.h"

namespace RetroManager
{

namespace fs = std::filesystem;
using GenericData::Error;

namespace
{

// Seconds since 1970 of a file time; 0 when it cannot be read.
std::int64_t UnixSeconds(const fs::directory_entry& entry)
{
    std::error_code ec;
    const fs::file_time_type time = entry.last_write_time(ec);
    if (ec)
        return 0;
    const auto system = std::chrono::clock_cast<std::chrono::system_clock>(time);
    return std::chrono::duration_cast<std::chrono::seconds>(system.time_since_epoch()).count();
}

// The entry for a path; `entry` is refreshed first so that the status calls see the file as it is now.
FileEntry MakeEntry(const fs::directory_entry& entry, std::string name)
{
    FileEntry result;
    result.name = std::move(name);
    std::error_code ec;
    const fs::file_status linkStatus = entry.symlink_status(ec);
    result.isSymlink = !ec && fs::is_symlink(linkStatus);
    const fs::file_status status = entry.status(ec);
    if (ec || !fs::exists(status))
    {
        // A missing path, or a link that leads nowhere.
        if (result.isSymlink)
            result.linkState = LinkState::Broken;
        return result;
    }
    if (fs::is_directory(status))
        result.kind = FileKind::Directory;
    else if (fs::is_regular_file(status))
        result.kind = FileKind::File;
    else
        result.kind = FileKind::Other;
    if (result.kind == FileKind::File)
    {
        const std::uintmax_t size = entry.file_size(ec);
        result.size = ec ? 0 : static_cast<std::uint64_t>(size);
    }
    result.modifiedTime = UnixSeconds(entry);
    if (result.isSymlink)
    {
        result.linkState = LinkState::Resolved;
        const fs::path target = fs::read_symlink(entry.path(), ec);
        if (!ec)
            result.linkTarget = GenericData::Path::ToUtf8(target);
    }
    return result;
}

} // namespace

std::expected<std::unique_ptr<ShareFolder>, Error> ShareFolder::Open(const fs::path& root)
{
    std::error_code ec;
    if (!fs::is_directory(root, ec))
        return std::unexpected(Error(std::format("'{}' is not a folder", GenericData::Path::ToNativeUtf8(root))));
    std::unique_ptr<ShareFolder> folder(new ShareFolder());
    folder->m_root = root;
    folder->m_hasRomsFolder = fs::is_directory(root / "roms", ec);
    return folder;
}

std::string ShareFolder::Describe() const
{
    return "folder " + GenericData::Path::ToNativeUtf8(m_root);
}

std::string ShareFolder::SystemDirectory(std::string_view systemId) const
{
    return (m_hasRomsFolder ? "/roms/" : "/") + std::string(systemId);
}

std::expected<fs::path, Error> ShareFolder::LocalPath(std::string_view sharePath) const
{
    fs::path local = m_root;
    for (const std::string& part : SharePath::Split(sharePath))
    {
        if (part.find_first_of(std::string_view("\\:\0", 3)) != std::string::npos)
            return std::unexpected(Error(std::format("'{}' is not a valid share path ('{}' is not a plain name)", sharePath, part)));
        local /= GenericData::Path::FromUtf8(part);
    }
    return local;
}

std::expected<FileEntry, Error> ShareFolder::Stat(std::string_view sharePath) const
{
    const std::expected<fs::path, Error> local = LocalPath(sharePath);
    if (!local)
        return std::unexpected(local.error());
    return MakeEntry(fs::directory_entry(*local), SharePath::FileName(sharePath));
}

std::expected<std::vector<FileEntry>, Error> ShareFolder::ListDirectory(std::string_view sharePath) const
{
    const std::expected<fs::path, Error> local = LocalPath(sharePath);
    if (!local)
        return std::unexpected(local.error());
    std::error_code ec;
    if (!fs::is_directory(*local, ec))
        return std::unexpected(Error(std::format("'{}' is not a directory in {}", sharePath, Describe())));
    fs::directory_iterator iterator(*local, ec);
    if (ec)
        return std::unexpected(Error(std::format("cannot list '{}' in {}: {}", sharePath, Describe(), ec.message())));
    std::vector<FileEntry> entries;
    for (const fs::directory_entry& item : iterator)
        entries.push_back(MakeEntry(item, GenericData::Path::ToUtf8(item.path().filename())));
    std::ranges::sort(entries, {}, &FileEntry::name);
    return entries;
}

std::expected<std::unique_ptr<GenericData::IReadSource>, Error> ShareFolder::OpenFile(std::string_view sharePath) const
{
    const std::expected<fs::path, Error> local = LocalPath(sharePath);
    if (!local)
        return std::unexpected(local.error());
    std::error_code ec;
    if (!fs::is_regular_file(*local, ec))
        return std::unexpected(Error(std::format("'{}' is not a file in {}", sharePath, Describe())));
    std::expected<std::unique_ptr<LocalFileContentSource>, Error> source = LocalFileContentSource::Open(*local);
    if (!source)
        return std::unexpected(source.error());
    return std::unique_ptr<GenericData::IReadSource>(std::move(*source));
}

} // namespace RetroManager
