#include "Scraper/LaunchBox/LaunchBoxKeyTable.h"

#include <algorithm>

namespace RetroManager
{

namespace
{

// Orders entries by their key text.
struct KeyLess
{
    const std::string& pool;

    std::string_view Key(const LaunchBoxKeyTable::Entry& entry) const { return std::string_view(pool).substr(entry.offset, entry.length); }
    bool operator()(const LaunchBoxKeyTable::Entry& a, const LaunchBoxKeyTable::Entry& b) const { return Key(a) < Key(b); }
    bool operator()(const LaunchBoxKeyTable::Entry& a, std::string_view b) const { return Key(a) < b; }
};

} // namespace

void LaunchBoxKeyTable::Add(std::string_view key, std::int32_t id)
{
    Entry entry;
    entry.offset = static_cast<std::uint32_t>(m_pool.size());
    entry.length = static_cast<std::uint32_t>(key.size());
    entry.id = id;
    m_pool.append(key);
    m_entries.push_back(entry);
}

void LaunchBoxKeyTable::Freeze()
{
    std::sort(m_entries.begin(), m_entries.end(), KeyLess{m_pool});
}

std::int32_t LaunchBoxKeyTable::Find(std::string_view key) const
{
    const auto found = std::lower_bound(m_entries.begin(), m_entries.end(), key, KeyLess{m_pool});
    if (found == m_entries.end() || KeyOf(*found) != key)
        return 0;
    return found->id;
}

bool LaunchBoxKeyTable::Assign(std::string pool, std::vector<Entry> entries)
{
    std::string_view previous;
    bool first = true;
    for (const Entry& entry : entries)
    {
        if (static_cast<std::uint64_t>(entry.offset) + entry.length > pool.size())
            return false;
        const std::string_view key = std::string_view(pool).substr(entry.offset, entry.length);
        if (!first && key < previous)
            return false;
        previous = key;
        first = false;
    }
    m_pool = std::move(pool);
    m_entries = std::move(entries);
    return true;
}

} // namespace RetroManager
