#pragma once

#include <expected>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "Error.h"
#include "Systems/RetroSystemInfo.h"

namespace RetroManager
{

// The table of systems the application knows (App/Assets/Data/Systems.json, plan 6). A plain value: loading it and
// keeping it where it is needed is the caller's business.
class RetroSystemTable
{
public:
    // Reads and validates a Systems.json file. Every error names the entry it is about.
    static std::expected<RetroSystemTable, GenericData::Error> Load(const std::filesystem::path& file);
    // The same from text (for tests).
    static std::expected<RetroSystemTable, GenericData::Error> LoadText(std::string_view text);

    // The name a category is written as in Systems.json.
    static std::string_view CategoryName(RetroSystemCategory category);

    // All systems in file order.
    const std::vector<RetroSystemInfo>& Systems() const { return m_systems; }

    // The system with this id, or null.
    const RetroSystemInfo* Find(std::string_view id) const;
    // The system with this cache id, or null.
    const RetroSystemInfo* FindByCacheId(int cacheId) const;

    // The system a heading of a BIOS list names: one of its BiosListNames, else its DisplayName or Id, compared without regard to case and
    // to spaces around the text. Null when none matches.
    const RetroSystemInfo* FindByBiosListHeading(std::string_view heading) const;

    // The system's display name; the id itself when the id is not in the table.
    std::string DisplayName(std::string_view id) const;

private:
    std::vector<RetroSystemInfo> m_systems;
    std::unordered_map<std::string, std::size_t> m_byId;
    std::unordered_map<int, std::size_t> m_byCacheId;
};

} // namespace RetroManager
