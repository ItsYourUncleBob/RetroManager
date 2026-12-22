#pragma once

#include <filesystem>
#include <memory>
#include <string>

#include "Sources/FileSource.h"
#include "Support/TestFolder.h"
#include "Support/TestShareTree.h"

namespace RetroManagerTests
{

// The same made-up tree as a folder ("<root>/roms/<system>") and as a disk image, so that a test can expect the same answers from
// both. Removed when the object goes out of scope; declare it before anything that keeps a source open.
class TestTreeSources
{
public:
    // `withImage` false skips the image (it holds 6 MB at most, and building it takes time).
    TestTreeSources(const std::string& name, const TestShareTree& tree, bool withImage = true);

    // New source objects each call.
    std::shared_ptr<RetroManager::FileSource> OpenFolder() const;
    std::shared_ptr<RetroManager::FileSource> OpenImage() const;
    const std::filesystem::path& FolderRoot() const { return m_root; }
    const std::filesystem::path& ImagePath() const { return m_imagePath; }
    // A folder of the temporary area that is not part of either source.
    const std::filesystem::path& WorkFolder() const { return m_work; }

private:
    TestFolder m_folder;
    std::filesystem::path m_root;
    std::filesystem::path m_imagePath;
    std::filesystem::path m_work;
};

} // namespace RetroManagerTests
