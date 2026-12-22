#include "Browser/ExportTask.h"

#include "Browser/DirectoryExporter.h"
#include "Browser/FileExporter.h"

namespace RetroManager
{

ExportTask::ExportTask(std::shared_ptr<const FileSource> source, std::string sharePath, std::filesystem::path destination, std::string folderName, bool isDirectory,
                       std::shared_ptr<BrowserTaskState> state)
    : m_source(std::move(source)), m_sharePath(std::move(sharePath)), m_destination(std::move(destination)), m_folderName(std::move(folderName)),
      m_isDirectory(isDirectory), m_state(std::move(state))
{
}

std::unique_ptr<ExportTask> ExportTask::ForFile(std::shared_ptr<const FileSource> source, std::string sharePath, std::filesystem::path destinationFile,
                                                std::shared_ptr<BrowserTaskState> state)
{
    return std::unique_ptr<ExportTask>(new ExportTask(std::move(source), std::move(sharePath), std::move(destinationFile), {}, false, std::move(state)));
}

std::unique_ptr<ExportTask> ExportTask::ForDirectory(std::shared_ptr<const FileSource> source, std::string sharePath, std::filesystem::path destinationFolder,
                                                     std::string folderName, std::shared_ptr<BrowserTaskState> state)
{
    return std::unique_ptr<ExportTask>(new ExportTask(std::move(source), std::move(sharePath), std::move(destinationFolder), std::move(folderName), true, std::move(state)));
}

void ExportTask::Run()
{
    // A cancel of the task itself (its group, a pool shutdown) stops the copy through the shared flag.
    if (IsCancelled())
        m_state->cancel = true;
    try
    {
        if (m_isDirectory)
            m_result = DirectoryExporter::ExportDirectory(*m_source, m_sharePath, m_destination, m_folderName, m_state.get());
        else
            m_result = FileExporter::ExportFile(*m_source, m_sharePath, m_destination, m_state.get());
    }
    catch (...)
    {
        m_state->finished = true;
        throw;
    }
    m_state->finished = true;
}

} // namespace RetroManager
