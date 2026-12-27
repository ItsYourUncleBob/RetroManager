#pragma once

#include <map>
#include <string>

#include "Export/ExportDestinationView.h"

namespace RetroManagerTests
{

// A destination held in memory for the planner tests: files with a size and a time, game list texts, and a count of the questions asked.
class TestMemoryDestination : public RetroManager::ExportDestinationView
{
public:
    void AddFile(const std::string& path, std::uint64_t size, std::int64_t time)
    {
        RetroManager::ExportDestinationFile file;
        file.exists = true;
        file.size = size;
        file.time = time;
        m_files[path] = file;
    }
    void AddDirectory(const std::string& path)
    {
        RetroManager::ExportDestinationFile file;
        file.exists = true;
        file.isDirectory = true;
        m_files[path] = file;
    }
    void SetText(const std::string& path, const std::string& text)
    {
        m_texts[path] = text;
        AddFile(path, text.size(), 1700000000);
    }
    void Remove(const std::string& path) { m_files.erase(path); }

    [[nodiscard]] RetroManager::ExportDestinationFile Find(std::string_view path) const override
    {
        ++m_findCount;
        const auto it = m_files.find(std::string(path));
        return it == m_files.end() ? RetroManager::ExportDestinationFile{} : it->second;
    }
    [[nodiscard]] std::expected<std::optional<std::string>, GenericData::Error> ReadText(std::string_view path) const override
    {
        const auto it = m_texts.find(std::string(path));
        return it == m_texts.end() ? std::optional<std::string>() : std::optional<std::string>(it->second);
    }
    [[nodiscard]] std::size_t FindCount() const { return m_findCount; }

private:
    std::map<std::string, RetroManager::ExportDestinationFile> m_files;
    std::map<std::string, std::string> m_texts;
    mutable std::size_t m_findCount = 0;
};

} // namespace RetroManagerTests
