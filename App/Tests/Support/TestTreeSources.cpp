#include "Support/TestTreeSources.h"

#include <stdexcept>

#include "Sources/DiskImage.h"
#include "Sources/ShareFolder.h"
#include "Support/TestDiskImage.h"
#include "Support/TestExt4Writer.h"

namespace RetroManagerTests
{

TestTreeSources::TestTreeSources(const std::string& name, const TestShareTree& tree, bool withImage)
    : m_folder(name), m_root(m_folder.Path() / "folder"), m_imagePath(m_folder.Path() / "Test.img"), m_work(m_folder.Path() / "work")
{
    tree.WriteToFolder(m_root);
    std::filesystem::create_directories(m_work);
    if (!withImage)
        return;
    TestExt4Options options;
    options.blockSize = 4096;
    TestExt4Writer writer(options);
    tree.WriteTo(writer);
    const TestExt4Image ext4 = writer.Build();
    TestDiskImage::WriteFile(m_imagePath, TestDiskImage::BuildBatoceraLike(ext4).bytes);
}

std::shared_ptr<RetroManager::FileSource> TestTreeSources::OpenFolder() const
{
    auto folder = RetroManager::ShareFolder::Open(m_root);
    if (!folder)
        throw std::runtime_error(folder.error().ToString());
    return std::shared_ptr<RetroManager::FileSource>(std::move(*folder));
}

std::shared_ptr<RetroManager::FileSource> TestTreeSources::OpenImage() const
{
    auto image = RetroManager::DiskImage::Open(m_imagePath);
    if (!image)
        throw std::runtime_error(image.error().ToString());
    return std::shared_ptr<RetroManager::FileSource>(std::move(*image));
}

} // namespace RetroManagerTests
