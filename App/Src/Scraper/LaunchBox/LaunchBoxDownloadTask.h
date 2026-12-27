#pragma once

#include <atomic>
#include <filesystem>
#include <memory>
#include <string>

#include "GDHttpClient.h"
#include "GDWorkerTask.h"
#include "Scraper/LaunchBox/LaunchBoxDownloader.h"

namespace RetroManager
{

// "Download LaunchBox Data" on a worker: LaunchBoxDownloader::Download of the dump into the LaunchBox folder. The progress dialog reads
// `progress` (phase and bytes) from the main thread and sets `cancel`. After a download the index is stale: the caller then runs a
// LaunchBoxImageIndexTask.
class LaunchBoxDownloadTask : public GenericData::GDWorkerTask
{
public:
    LaunchBoxDownloadTask(std::shared_ptr<GenericData::GDHttpClient> client, std::filesystem::path folder, std::shared_ptr<LaunchBoxProgress> progress,
                          std::shared_ptr<std::atomic<bool>> cancel)
        : m_client(std::move(client)), m_folder(std::move(folder)), m_progress(std::move(progress)), m_cancel(std::move(cancel))
    {
    }
    void Run() override;

    // Read on the main thread after delivery. True when the files are in place; else Error says why (Cancelled tells a cancel apart).
    bool Succeeded() const { return m_succeeded; }
    bool WasCancelled() const { return m_cancelled; }
    const std::string& Error() const { return m_error; }
    const LaunchBoxDownloader::Result& Result() const { return m_result; }

private:
    std::shared_ptr<GenericData::GDHttpClient> m_client;
    std::filesystem::path m_folder;
    std::shared_ptr<LaunchBoxProgress> m_progress;
    std::shared_ptr<std::atomic<bool>> m_cancel;
    LaunchBoxDownloader::Result m_result;
    std::string m_error;
    bool m_succeeded = false;
    bool m_cancelled = false;
};

} // namespace RetroManager
