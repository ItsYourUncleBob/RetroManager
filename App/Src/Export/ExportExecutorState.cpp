#include "Export/ExportExecutorState.h"

#include "Import/ImportSourceSet.h"

namespace RetroManager
{

std::shared_ptr<const FileSource> ExportExecutorState::SourceForThisThread(std::size_t sourceIndex, std::string& problem)
{
    const std::pair<std::thread::id, std::size_t> key{std::this_thread::get_id(), sourceIndex};
    {
        const std::lock_guard<std::mutex> lock(m_mutex);
        const auto found = m_slots.find(key);
        if (found != m_slots.end())
        {
            problem = found->second.problem;
            return found->second.source;
        }
    }
    // Only this thread asks for its own key, so opening outside the lock cannot race with another opening of the same one.
    Slot slot;
    if (sourceIndex < plan->sources.size())
        slot.source = ImportSourceSet::Open(plan->sources[sourceIndex], slot.problem);
    else
        slot.problem = "the plan names a source that does not exist";
    problem = slot.problem;
    std::shared_ptr<const FileSource> source = slot.source;
    const std::lock_guard<std::mutex> lock(m_mutex);
    m_slots.emplace(key, std::move(slot));
    return source;
}

} // namespace RetroManager
