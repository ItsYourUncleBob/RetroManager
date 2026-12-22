#include "Import/ImportReadTask.h"

namespace RetroManager
{

ImportReadTask::ImportReadTask(std::shared_ptr<const ImportSnapshot> snapshot, std::shared_ptr<const ImportSourceSet> sources, std::size_t system, std::size_t source,
                               std::shared_ptr<const std::unordered_set<std::string>> wanted, std::shared_ptr<std::atomic<bool>> cancel)
    : m_snapshot(std::move(snapshot)), m_sources(std::move(sources)), m_system(system), m_source(source), m_wanted(std::move(wanted)), m_cancel(std::move(cancel))
{
}

ImportReadTask::ImportReadTask(std::shared_ptr<const ImportSnapshot> snapshot, std::shared_ptr<const ImportSourceSet> sources, std::size_t system, std::size_t source,
                               std::shared_ptr<const std::vector<std::string>> romPaths, std::shared_ptr<std::atomic<bool>> cancel)
    : m_snapshot(std::move(snapshot)), m_sources(std::move(sources)), m_system(system), m_source(source), m_romPaths(std::move(romPaths)), m_cancel(std::move(cancel))
{
}

void ImportReadTask::Run()
{
    if (IsCancelled() || m_cancel->load())
        return;
    if (m_romPaths != nullptr)
        ImportReader::ResolvePattern(*m_snapshot, *m_sources, m_system, m_source, *m_romPaths, m_read, m_cancel.get());
    else
        m_read = ImportReader::ReadList(*m_snapshot, *m_sources, m_system, m_source, m_wanted.get(), m_cancel.get());
}

} // namespace RetroManager
