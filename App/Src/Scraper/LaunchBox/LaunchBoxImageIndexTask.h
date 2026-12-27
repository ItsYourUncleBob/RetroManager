#pragma once

#include <atomic>
#include <filesystem>
#include <memory>
#include <string>

#include "GDWorkerTask.h"
#include "Scraper/LaunchBox/LaunchBoxImageIndexStore.h"

namespace RetroManager
{

// "Build LaunchBox Index" (and what a scrape runs first) on a worker: LaunchBoxImageIndexStore::Get of a folder: the kept index, the index file
// (a fraction of a second), or a build from Metadata.xml (seconds). Progress and cancel as in LaunchBoxDownloadTask.
class LaunchBoxImageIndexTask : public GenericData::GDWorkerTask
{
public:
    LaunchBoxImageIndexTask(std::filesystem::path folder, std::shared_ptr<LaunchBoxProgress> progress, std::shared_ptr<std::atomic<bool>> cancel)
        : m_folder(std::move(folder)), m_progress(std::move(progress)), m_cancel(std::move(cancel))
    {
    }
    // Where the index file is kept; the LaunchBox folder's own file when not set.
    void SetIndexFile(std::filesystem::path file) { m_indexFile = std::move(file); }
    void Run() override;

    // Read on the main thread after delivery. Null when the index could not be had; Error says why.
    const std::shared_ptr<const LaunchBoxImageIndex>& Index() const { return m_index; }
    const std::string& Error() const { return m_error; }
    bool WasCancelled() const { return m_cancelled; }
    LaunchBoxImageIndexStore::Source Source() const { return m_source; }
    // Not empty when a built index could not be saved.
    const std::string& SaveProblem() const { return m_saveProblem; }

private:
    std::filesystem::path m_folder;
    std::filesystem::path m_indexFile;
    std::shared_ptr<LaunchBoxProgress> m_progress;
    std::shared_ptr<std::atomic<bool>> m_cancel;
    std::shared_ptr<const LaunchBoxImageIndex> m_index;
    std::string m_error;
    std::string m_saveProblem;
    LaunchBoxImageIndexStore::Source m_source = LaunchBoxImageIndexStore::Source::Kept;
    bool m_cancelled = false;
};

} // namespace RetroManager
