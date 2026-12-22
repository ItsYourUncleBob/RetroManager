#pragma once

#include <filesystem>
#include <memory>
#include <string>

#include "Browser/BrowserTaskState.h"
#include "Browser/ExportResult.h"
#include "GDWorkerTask.h"
#include "Sources/FileSource.h"

namespace RetroManager
{

// Exports one file or one directory on a worker (FileExporter, DirectoryExporter). The shared state carries the cancel flag in and the
// progress out; the result is read on the main thread after delivery.
class ExportTask : public GenericData::GDWorkerTask
{
public:
    // One file to `destinationFile`.
    static std::unique_ptr<ExportTask> ForFile(std::shared_ptr<const FileSource> source, std::string sharePath, std::filesystem::path destinationFile,
                                               std::shared_ptr<BrowserTaskState> state);
    // A directory to `destinationFolder / folderName`.
    static std::unique_ptr<ExportTask> ForDirectory(std::shared_ptr<const FileSource> source, std::string sharePath, std::filesystem::path destinationFolder,
                                                    std::string folderName, std::shared_ptr<BrowserTaskState> state);

    void Run() override;
    const ExportResult& Result() const { return m_result; }
    bool IsDirectory() const { return m_isDirectory; }
    const std::string& SharePathText() const { return m_sharePath; }

private:
    ExportTask(std::shared_ptr<const FileSource> source, std::string sharePath, std::filesystem::path destination, std::string folderName, bool isDirectory,
               std::shared_ptr<BrowserTaskState> state);

    std::shared_ptr<const FileSource> m_source;
    std::string m_sharePath;
    std::filesystem::path m_destination;
    std::string m_folderName;
    bool m_isDirectory;
    std::shared_ptr<BrowserTaskState> m_state;
    ExportResult m_result;
};

} // namespace RetroManager
