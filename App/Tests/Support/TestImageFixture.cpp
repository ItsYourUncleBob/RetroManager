#include "Support/TestImageFixture.h"

namespace RetroManagerTests
{

TestImageFixture::TestImageFixture(const std::string& name, std::uint32_t blockSize, bool is64Bit)
    : TestImageFixture(name, blockSize, TestShareTree::Everything(blockSize), is64Bit)
{
}

TestImageFixture::TestImageFixture(const std::string& name, std::uint32_t blockSize, TestShareTree tree, bool is64Bit, std::uint64_t totalBytes)
    : m_folder(name), m_imagePath(m_folder.Path() / "Test.img"), m_tree(std::move(tree))
{
    TestExt4Options options;
    options.blockSize = blockSize;
    options.is64Bit = is64Bit;
    if (totalBytes != 0)
        options.totalBytes = totalBytes;
    TestExt4Writer writer(options);
    m_tree.WriteTo(writer);
    m_ext4 = writer.Build();
    m_disk = TestDiskImage::BuildBatoceraLike(m_ext4);
    TestDiskImage::WriteFile(m_imagePath, m_disk.bytes);
}

std::filesystem::path TestImageFixture::WriteVariant(const std::string& fileName, const std::vector<std::byte>& bytes) const
{
    const std::filesystem::path path = m_folder.Path() / fileName;
    TestDiskImage::WriteFile(path, bytes);
    return path;
}

} // namespace RetroManagerTests
