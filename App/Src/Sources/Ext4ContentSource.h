#pragma once

#include <memory>

#include "Sources/ContentSource.h"
#include "Sources/Ext4ExtentMap.h"
#include "Sources/Ext4FileSystem.h"

namespace RetroManager
{

// A file inside an ext4 file system (from the old DeferredExt4ContentSource). The extent map is read once when the object is made,
// so reads go straight to the data and the object holds no handle of its own: it is safe for several threads at once, and it must
// not outlive the Ext4FileSystem (and so the image) it was made from.
class Ext4ContentSource : public ContentSource
{
public:
    static std::expected<std::unique_ptr<Ext4ContentSource>, GenericData::Error> Open(const Ext4FileSystem& fs, const Ext4InodeInfo& file);

    std::uint64_t Size() const override { return m_map.size; }
    std::expected<std::size_t, GenericData::Error> Read(std::uint64_t offset, std::span<std::byte> out) const override;

private:
    Ext4ContentSource(const Ext4FileSystem& fs, Ext4ExtentMap map) : m_fs(fs), m_map(std::move(map)) {}

    const Ext4FileSystem& m_fs;
    Ext4ExtentMap m_map;
};

} // namespace RetroManager
