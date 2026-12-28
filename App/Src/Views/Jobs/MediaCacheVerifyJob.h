#pragma once

#include <atomic>
#include <filesystem>
#include <memory>
#include <string>

#include "GDTaskGroup.h"
#include "GDWorkerTask.h"
#include "Scraper/Media/MediaCacheVerifier.h"
#include "Views/Jobs/RetroRunnerJob.h"

namespace GenericData
{
class GDEApplication;
}

namespace RetroManager
{

class RetroSystemTable;

// Verify Media Cache (MediaCacheVerifyTask) under the progress dialog. The walk has no count to show, so the dialog says what it is doing and the
// bar stays undetermined. Cancel stops the walk; nothing is removed or saved then. The job ends when the task has been delivered. The project is
// not touched by the job. Main thread only.
class MediaCacheVerifyJob : public RetroRunnerJob
{
public:
    MediaCacheVerifyJob(GenericData::GDEApplication& application, std::filesystem::path cacheRoot, const RetroSystemTable& table, std::string command);
    ~MediaCacheVerifyJob() override;

    std::string Label() const override;
    float Progress() const override { return -1.0f; }
    void Cancel() override;

    // True when the walk ran to its end or was cancelled (the result says which); false when it could not run (see Error) or the job was dropped.
    [[nodiscard]] bool HasResult() const { return m_hasResult; }
    [[nodiscard]] const VerifyResult& Result() const { return m_result; }
    [[nodiscard]] const std::string& Error() const { return m_error; }

protected:
    void StartRunner() override;
    void CancelRunner() override;
    void DestroyRunner() override;
    std::string CancelledText() const override;

private:
    void OnTaskFinished(GenericData::GDWorkerTask& task);

    GenericData::GDEApplication& m_application;
    std::filesystem::path m_cacheRoot;
    const RetroSystemTable& m_table;
    std::shared_ptr<std::atomic<bool>> m_cancel;
    GenericData::GDTaskGroup m_group;
    VerifyResult m_result;
    std::string m_error;
    bool m_hasResult = false;
};

} // namespace RetroManager
