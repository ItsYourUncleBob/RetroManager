#include "Sources/Ext4ContentSource.h"

#include <format>

namespace RetroManager
{

using GenericData::Error;

std::expected<std::unique_ptr<Ext4ContentSource>, Error> Ext4ContentSource::Open(const Ext4FileSystem& fs, const Ext4InodeInfo& file)
{
    if (!file.IsRegularFile())
        return std::unexpected(Error(std::format("inode {} is not a regular file", file.number)));
    std::expected<Ext4ExtentMap, Error> map = fs.MapFile(file);
    if (!map)
        return std::unexpected(map.error());
    return std::unique_ptr<Ext4ContentSource>(new Ext4ContentSource(fs, std::move(*map)));
}

std::expected<std::size_t, Error> Ext4ContentSource::Read(std::uint64_t offset, std::span<std::byte> out) const
{
    return m_fs.ReadFileBytes(m_map, offset, out);
}

} // namespace RetroManager
