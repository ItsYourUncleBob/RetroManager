#pragma once

#include <atomic>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

#include "GDWorkerTask.h"
#include "Import/ImportReader.h"

namespace RetroManager
{

// Reads one system of one source on a worker (ImportReader::ReadList), or, for a pattern source, finds the media of a list of ROM paths
// (ImportReader::ResolvePattern). Owns shared, read-only inputs; the result is read on the main thread after delivery.
class ImportReadTask : public GenericData::GDWorkerTask
{
public:
    // A list read.
    ImportReadTask(std::shared_ptr<const ImportSnapshot> snapshot, std::shared_ptr<const ImportSourceSet> sources, std::size_t system, std::size_t source,
                   std::shared_ptr<const std::unordered_set<std::string>> wanted, std::shared_ptr<std::atomic<bool>> cancel);
    // A pattern resolution for `romPaths`.
    ImportReadTask(std::shared_ptr<const ImportSnapshot> snapshot, std::shared_ptr<const ImportSourceSet> sources, std::size_t system, std::size_t source,
                   std::shared_ptr<const std::vector<std::string>> romPaths, std::shared_ptr<std::atomic<bool>> cancel);
    void Run() override;
    std::size_t SystemIndex() const { return m_system; }
    std::size_t SourceIndex() const { return m_source; }
    bool IsPattern() const { return m_romPaths != nullptr; }
    ImportListRead& Read() { return m_read; }

private:
    std::shared_ptr<const ImportSnapshot> m_snapshot;
    std::shared_ptr<const ImportSourceSet> m_sources;
    std::size_t m_system;
    std::size_t m_source;
    std::shared_ptr<const std::unordered_set<std::string>> m_wanted;
    std::shared_ptr<const std::vector<std::string>> m_romPaths;
    std::shared_ptr<std::atomic<bool>> m_cancel;
    ImportListRead m_read;
};

} // namespace RetroManager
