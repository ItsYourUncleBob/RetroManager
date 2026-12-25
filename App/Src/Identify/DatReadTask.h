#pragma once

#include <atomic>
#include <memory>
#include <vector>

#include "GDWorkerTask.h"
#include "Identify/DatFileRef.h"
#include "Identify/DatReadResult.h"
#include "Identify/IdentifyHit.h"
#include "Identify/IdentifyWanted.h"

namespace RetroManager
{

// Reads one DAT file on a worker and keeps the entries that match a wanted key (DatHitSink). One task per file.
class DatReadTask : public GenericData::GDWorkerTask
{
public:
    DatReadTask(std::size_t fileIndex, DatFileRef file, std::shared_ptr<const IdentifyWanted> wanted, std::shared_ptr<std::atomic<bool>> cancel)
        : m_fileIndex(fileIndex), m_file(std::move(file)), m_wanted(std::move(wanted)), m_cancel(std::move(cancel))
    {
    }
    void Run() override;

    // Read on the main thread after delivery.
    const DatFileRef& File() const { return m_file; }
    const DatReadResult& Result() const { return m_result; }
    std::vector<IdentifyHit>& Hits() { return m_hits; }

private:
    std::size_t m_fileIndex;
    DatFileRef m_file;
    std::shared_ptr<const IdentifyWanted> m_wanted;
    std::shared_ptr<std::atomic<bool>> m_cancel;
    DatReadResult m_result;
    std::vector<IdentifyHit> m_hits;
};

} // namespace RetroManager
