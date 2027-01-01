#pragma once

#include <set>
#include <string>

#include "GDWorkerTask.h"
#include "Hashing/ChecksumPlan.h"

namespace RetroManager
{

// SourceChecksumLook on a worker.
class ChecksumLookTask : public GenericData::GDWorkerTask
{
public:
    ChecksumLookTask(ImportSourceInfo source, std::set<std::string> arcade);
    void Run() override;

    // Read on the main thread after delivery.
    ChecksumPlan& Plan() { return m_plan; }

private:
    ImportSourceInfo m_source;
    std::set<std::string> m_arcade;
    ChecksumPlan m_plan;
};

} // namespace RetroManager
