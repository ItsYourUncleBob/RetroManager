#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace RetroManager
{

// A table of text keys and the LaunchBox game id each names, as two flat arrays (a text pool and a sorted array of entries) so that it
// loads from a file with a copy and is found by a binary search. Filled once (Add, then Freeze), read-only afterwards.
class LaunchBoxKeyTable
{
public:
    // One entry: where its key is in the pool, and the id.
    struct Entry
    {
        std::uint32_t offset = 0;
        std::uint32_t length = 0;
        std::int32_t id = 0;
    };
    static_assert(sizeof(Entry) == 12);

    // Building: keys must be distinct (the second of two equal keys is ignored by the search).
    void Add(std::string_view key, std::int32_t id);
    // Sorts the entries; call once after the last Add.
    void Freeze();

    // The id of the key, or 0.
    [[nodiscard]] std::int32_t Find(std::string_view key) const;
    [[nodiscard]] std::size_t Size() const { return m_entries.size(); }

    // For saving and loading.
    [[nodiscard]] const std::string& Pool() const { return m_pool; }
    [[nodiscard]] const std::vector<Entry>& Entries() const { return m_entries; }
    // Takes a saved table; false when an entry points outside the pool or the entries are not sorted (nothing is taken).
    [[nodiscard]] bool Assign(std::string pool, std::vector<Entry> entries);

private:
    [[nodiscard]] std::string_view KeyOf(const Entry& entry) const { return std::string_view(m_pool).substr(entry.offset, entry.length); }

    std::string m_pool;
    std::vector<Entry> m_entries;
};

} // namespace RetroManager
