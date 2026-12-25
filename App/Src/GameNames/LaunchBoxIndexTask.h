#pragma once

#include <atomic>
#include <filesystem>
#include <memory>
#include <string>

#include "GDWorkerTask.h"
#include "GameNames/LaunchBoxNameIndex.h"

namespace RetroManager
{

// Gets the LaunchBox index of a folder on a worker (LaunchBoxIndexStore::Get): the kept one, or a build of a few seconds.
class LaunchBoxIndexTask : public GenericData::GDWorkerTask
{
public:
    LaunchBoxIndexTask(std::filesystem::path folder, std::shared_ptr<std::atomic<bool>> cancel) : m_folder(std::move(folder)), m_cancel(std::move(cancel)) {}
    void Run() override;

    // Read on the main thread after delivery. Null when the index could not be had; Error says why.
    const std::shared_ptr<const LaunchBoxNameIndex>& Index() const { return m_index; }
    const std::string& Error() const { return m_error; }
    // True when this call built the index (it was not kept).
    bool WasBuilt() const { return m_built; }

private:
    std::filesystem::path m_folder;
    std::shared_ptr<std::atomic<bool>> m_cancel;
    std::shared_ptr<const LaunchBoxNameIndex> m_index;
    std::string m_error;
    bool m_built = false;
};

} // namespace RetroManager
