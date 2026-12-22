#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "Error.h"
#include "Hashing/RomIndexEntry.h"

namespace RetroManager
{

// The remembered hashes of the files of one source, so that a file is hashed again only when its size or modification time changed.
// A JSON file { "$format": "RetroManager.RomIndex", "$formatVersion": 1, "files": [ { "path", "size", "time", "hashedSize", "crc32",
// "md5", "sha1", "hashed": "file" | "zipEntry", "entry" } ... ] }, entries sorted by path (Docs/Design/Sources.md).
//
// Main thread only. Where the file lives is decided by RomIndexLocation.
class RomIndex
{
public:
    static constexpr std::string_view FormatName = "RetroManager.RomIndex";
    static constexpr int FormatVersion = 1;

    // Reads an index. A missing file is an empty index; a file that is not valid JSON, has another format or a newer version, or
    // has an entry that is not valid is an Error naming the file.
    [[nodiscard]] static std::expected<RomIndex, GenericData::Error> Load(const std::filesystem::path& file);
    // Like Load, but a damaged file gives an empty index and `warning` says why (and a warning is logged); the next Save replaces the
    // damaged file. `warning` is empty when the file was fine or absent.
    [[nodiscard]] static RomIndex LoadOrEmpty(const std::filesystem::path& file, std::string& warning);

    // The entry for the file, or null. A hit needs the same size and the same modification time.
    [[nodiscard]] const RomIndexEntry* Lookup(std::string_view relativePath, std::uint64_t size, std::int64_t modifiedTime) const;
    // Adds the entry or replaces the one with the same path.
    void Update(RomIndexEntry entry);
    // Removes the entry; false when it was not there.
    bool Remove(std::string_view relativePath);
    // Removes every entry whose path is not in `keep` (sorted not needed); returns how many went.
    std::size_t RemoveAllExcept(const std::vector<std::string>& keep);

    std::size_t Size() const { return m_entries.size(); }
    // True when something changed since Load or the last Save.
    bool IsDirty() const { return m_dirty; }
    // The entries sorted by path.
    [[nodiscard]] std::vector<const RomIndexEntry*> SortedEntries() const;

    // Writes the index atomically (a temporary file next to it, then a rename), creating the folder if needed. A failure leaves the
    // old file as it was. Clears IsDirty.
    [[nodiscard]] std::expected<void, GenericData::Error> Save(const std::filesystem::path& file);

    // The file as text (what Save writes).
    [[nodiscard]] std::string ToText() const;
    [[nodiscard]] static std::expected<RomIndex, GenericData::Error> FromText(std::string_view text, const std::filesystem::path& fileForErrors = {});

private:
    std::unordered_map<std::string, RomIndexEntry> m_entries;
    bool m_dirty = false;
};

} // namespace RetroManager
