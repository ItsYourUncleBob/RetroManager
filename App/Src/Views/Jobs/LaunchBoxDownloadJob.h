#pragma once

#include <atomic>
#include <filesystem>
#include <memory>
#include <string>

#include "GDHttpClient.h"
#include "GDTaskGroup.h"
#include "GDWorkerTask.h"
#include "Scraper/LaunchBox/LaunchBoxDownloader.h"
#include "Scraper/LaunchBox/LaunchBoxProgress.h"
#include "Views/Jobs/RetroRunnerJob.h"

namespace GenericData
{
class GDEApplication;
}

namespace RetroManager
{

// "Download LaunchBox Data" under the progress dialog: LaunchBoxDownloadTask (download, unpack; the old data is replaced only when the new set
// is complete), then LaunchBoxImageIndexTask (the index of the new data, so that the next scrape finds it ready). Cancel stops the current
// task; a cancelled or failed download leaves the old files as they were. Main thread only.
class LaunchBoxDownloadJob : public RetroRunnerJob
{
public:
    LaunchBoxDownloadJob(GenericData::GDEApplication& application, std::shared_ptr<GenericData::GDHttpClient> http, std::filesystem::path folder, std::string command);
    ~LaunchBoxDownloadJob() override;

    std::string Label() const override;
    float Progress() const override;
    void Cancel() override;

    // True when the files are in place (the dump was downloaded and unpacked).
    [[nodiscard]] bool Downloaded() const { return m_downloaded; }
    // True when the index of the new data was built too.
    [[nodiscard]] bool Indexed() const { return m_indexed; }
    // Why the download or the index failed (empty when neither did); "cancelled" for a cancel.
    [[nodiscard]] const std::string& Error() const { return m_error; }
    // A problem saving the built index (the data is fine; the index is built again at the next use).
    [[nodiscard]] const std::string& IndexSaveProblem() const { return m_saveProblem; }
    [[nodiscard]] std::uint64_t ZipBytes() const { return m_zipBytes; }
    [[nodiscard]] const std::filesystem::path& Folder() const { return m_folder; }

protected:
    void StartRunner() override;
    void CancelRunner() override;
    void DestroyRunner() override;
    std::string CancelledText() const override;

private:
    void OnTaskFinished(GenericData::GDWorkerTask& task);
    void StartIndex();

    GenericData::GDEApplication& m_application;
    std::shared_ptr<GenericData::GDHttpClient> m_http;
    std::filesystem::path m_folder;
    std::shared_ptr<LaunchBoxProgress> m_progress;
    std::shared_ptr<std::atomic<bool>> m_cancel;
    GenericData::GDTaskGroup m_group;
    bool m_downloaded = false;
    bool m_indexed = false;
    std::string m_error;
    std::string m_saveProblem;
    std::uint64_t m_zipBytes = 0;
};

} // namespace RetroManager