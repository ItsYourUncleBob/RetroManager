#include "ImageTool/MergeScummVmIndex.h"

namespace RetroManager
{

void MergeScummVmIndex::Add(const MergeScummVmId& id, const std::string& where)
{
    m_entries.emplace(id.id, Entry{id.engine, where});
}

std::optional<std::string> MergeScummVmIndex::Find(const MergeScummVmId& id) const
{
    const auto [first, last] = m_entries.equal_range(id.id);
    std::optional<std::string> found;
    for (auto entry = first; entry != last; ++entry)
    {
        // The smallest path, so that the answer does not depend on the order of the files.
        if (entry->second.engine.empty() || id.engine.empty() || entry->second.engine == id.engine)
        {
            if (!found || entry->second.where < *found)
                found = entry->second.where;
        }
    }
    return found;
}

} // namespace RetroManager
