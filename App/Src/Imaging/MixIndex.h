#pragma once

#include <expected>
#include <filesystem>
#include <map>
#include <string>

#include "Error.h"

namespace RetroManager
{

// The tags of the generated pictures of one system, kept in `Generated/<system id>/MixIndex.json`: "<output tag>/<rom stem>" to the MixTag the picture
// was made with. Derived data: losing it only makes every picture stale.
class MixIndex
{
public:
    // Reads the file. A missing file is an empty index; a file that cannot be read or parsed is an empty index and `problem` (when not null) says
    // why (everything is then stale and the next run writes it again).
    [[nodiscard]] static MixIndex Load(const std::filesystem::path& file, std::string* problem = nullptr);

    // The stored tag, or an empty text.
    [[nodiscard]] std::string Tag(const std::string& key) const;
    void Set(const std::string& key, const std::string& tag);
    void Erase(const std::string& key);
    [[nodiscard]] std::size_t Size() const { return m_tags.size(); }
    [[nodiscard]] bool Changed() const { return m_changed; }

    // Writes the file atomically (its folder is created). The index is then no longer Changed().
    [[nodiscard]] std::expected<void, GenericData::Error> Save(const std::filesystem::path& file);

private:
    std::map<std::string, std::string> m_tags;
    bool m_changed = false;
};

} // namespace RetroManager
