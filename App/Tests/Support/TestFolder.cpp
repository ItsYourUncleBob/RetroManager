#include "Support/TestFolder.h"

#include <system_error>

namespace RetroManagerTests
{

namespace fs = std::filesystem;

TestFolder::TestFolder(const std::string& name) : m_path(fs::temp_directory_path() / ("RetroManagerTests_" + name))
{
    Remove();
    fs::create_directories(m_path);
}

TestFolder::~TestFolder()
{
    Remove();
}

void TestFolder::Remove() const
{
    std::error_code ec;
    fs::remove_all(m_path, ec);
}

} // namespace RetroManagerTests
