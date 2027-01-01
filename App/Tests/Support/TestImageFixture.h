#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

#include "Support/TestDiskImage.h"
#include "Support/TestExt4Writer.h"
#include "Support/TestFolder.h"
#include "Support/TestShareTree.h"

namespace RetroManagerTests
{

// A test disk image on disk in a temporary folder: GPT, a FAT32 stand-in and an ext4 SHARE partition holding
// TestShareTree::Everything(blockSize). Removed when the fixture goes out of scope; declare it before anything that keeps the file
// open.
class TestImageFixture
{
public:
    TestImageFixture(const std::string& name, std::uint32_t blockSize, bool is64Bit = false);
    // An image of a tree of the caller's own.
    // `totalBytes` 0: the writer's default size of the file system.
    TestImageFixture(const std::string& name, std::uint32_t blockSize, TestShareTree tree, bool is64Bit = false, std::uint64_t totalBytes = 0);

    const std::filesystem::path& ImagePath() const { return m_imagePath; }
    const std::filesystem::path& FolderPath() const { return m_folder.Path(); }
    const TestShareTree& Tree() const { return m_tree; }
    const TestExt4Image& Ext4() const { return m_ext4; }
    const TestDisk& Disk() const { return m_disk; }
    // Writes bytes (a changed copy of the disk) to another file in the folder and returns its path.
    std::filesystem::path WriteVariant(const std::string& fileName, const std::vector<std::byte>& bytes) const;

private:
    TestFolder m_folder;
    std::filesystem::path m_imagePath;
    TestShareTree m_tree;
    TestExt4Image m_ext4;
    TestDisk m_disk;
};

} // namespace RetroManagerTests
