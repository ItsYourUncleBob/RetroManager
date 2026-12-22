#pragma once

#include <filesystem>
#include <string>

namespace RetroManagerTests
{

// A fresh, empty folder in the system temp folder, removed again when the object goes out of scope.
class TestFolder
{
public:
    explicit TestFolder(const std::string& name);
    ~TestFolder();
    TestFolder(const TestFolder&) = delete;
    TestFolder& operator=(const TestFolder&) = delete;

    const std::filesystem::path& Path() const { return m_path; }

private:
    void Remove() const;

    std::filesystem::path m_path;
};

} // namespace RetroManagerTests
