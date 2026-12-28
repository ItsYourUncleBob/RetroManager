#pragma once

#include <atomic>
#include <expected>
#include <filesystem>
#include <memory>

#include "Error.h"
#include "GDWorkerTask.h"
#include "Scraper/Media/MediaCacheVerifier.h"

namespace RetroManager
{

class RetroSystemTable;

// Verify Media Cache (MediaCacheVerifier::Verify) on a worker thread. The task owns the folder; the system table must outlive it (the application's
// table does). Read the result on the main thread after delivery; a cancelled run is a result with `cancelled` set (nothing was removed).
class MediaCacheVerifyTask : public GenericData::GDWorkerTask
{
public:
    MediaCacheVerifyTask(std::filesystem::path cacheRoot, const RetroSystemTable& table, std::shared_ptr<std::atomic<bool>> cancel);
    void Run() override;

    [[nodiscard]] const std::expected<VerifyResult, GenericData::Error>& Result() const { return m_result; }

private:
    std::filesystem::path m_cacheRoot;
    const RetroSystemTable& m_table;
    std::shared_ptr<std::atomic<bool>> m_cancel;
    std::expected<VerifyResult, GenericData::Error> m_result = std::unexpected(GenericData::Error("The verification did not run"));
};

} // namespace RetroManager
