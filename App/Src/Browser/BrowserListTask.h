#pragma once

#include <expected>
#include <memory>
#include <string>
#include <vector>

#include "Error.h"
#include "GDWorkerTask.h"
#include "Sources/FileSource.h"

namespace RetroManager
{

// Lists one directory of a source on a worker, in the browser's order (folders first, then names). The tree asks for this when a folder
// is expanded, so a folder with thousands of entries never stops the window.
class BrowserListTask : public GenericData::GDWorkerTask
{
public:
    BrowserListTask(std::shared_ptr<const FileSource> source, std::string sharePath, std::uint64_t node);

    void Run() override;

    // The tree node that asked, and the directory.
    std::uint64_t Node() const { return m_node; }
    const std::string& SharePathText() const { return m_sharePath; }
    // After delivery.
    std::expected<std::vector<FileEntry>, GenericData::Error>& Result() { return m_result; }

private:
    std::shared_ptr<const FileSource> m_source;
    std::string m_sharePath;
    std::uint64_t m_node;
    std::expected<std::vector<FileEntry>, GenericData::Error> m_result = std::unexpected(GenericData::Error("not listed"));
};

} // namespace RetroManager
