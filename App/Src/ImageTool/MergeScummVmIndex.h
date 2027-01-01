#pragma once

#include <optional>
#include <string>
#include <unordered_map>

#include "ImageTool/MergeScummVmId.h"

namespace RetroManager
{

// ScummVM games by their id. Equal ids of two different engines are different games; an id without an engine matches any.
class MergeScummVmIndex
{
public:
    void Add(const MergeScummVmId& id, const std::string& where);
    [[nodiscard]] std::optional<std::string> Find(const MergeScummVmId& id) const;

private:
    struct Entry
    {
        std::string engine;
        std::string where;
    };

    std::unordered_multimap<std::string, Entry> m_entries;
};

} // namespace RetroManager
