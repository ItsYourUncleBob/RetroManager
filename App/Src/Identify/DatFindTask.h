#pragma once

#include <atomic>
#include <memory>
#include <string>

#include "GDWorkerTask.h"
#include "Identify/DatFileFinder.h"
#include "Identify/IdentifySnapshot.h"
#include "Identify/IdentifyWanted.h"

namespace RetroManager
{

// The first step of reading, on a worker: works out what the games can be found by (it normalises a hash per game, which the main thread
// is spared) and, when there is anything to look for, lists the DAT files of the settings (a share or a checkout can be slow to list).
class DatFindTask : public GenericData::GDWorkerTask
{
public:
    DatFindTask(std::shared_ptr<const IdentifySnapshot> snapshot, std::shared_ptr<std::atomic<bool>> cancel) : m_snapshot(std::move(snapshot)), m_cancel(std::move(cancel)) {}
    void Run() override;

    // Read on the main thread after delivery.
    const std::shared_ptr<const IdentifyWanted>& Wanted() const { return m_wanted; }
    // Empty when there was nothing to look for.
    DatFileList& List() { return m_list; }

private:
    std::shared_ptr<const IdentifySnapshot> m_snapshot;
    std::shared_ptr<std::atomic<bool>> m_cancel;
    std::shared_ptr<const IdentifyWanted> m_wanted;
    DatFileList m_list;
};

} // namespace RetroManager
