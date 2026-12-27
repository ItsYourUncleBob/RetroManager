#include "Export/ExportFileRole.h"

#include <array>
#include <utility>

namespace RetroManager
{

namespace
{

constexpr std::array<std::pair<ExportFileRole, std::string_view>, 7> Names{{{ExportFileRole::Rom, "rom"},
                                                                            {ExportFileRole::Artifact, "artifact"},
                                                                            {ExportFileRole::Media, "media"},
                                                                            {ExportFileRole::Text, "text"},
                                                                            {ExportFileRole::Bios, "bios"},
                                                                            {ExportFileRole::GameList, "gamelist"},
                                                                            {ExportFileRole::Backup, "backup"}}};

} // namespace

std::string_view ExportFileRoles::Name(ExportFileRole role)
{
    for (const auto& [value, name] : Names)
    {
        if (value == role)
            return name;
    }
    return "artifact";
}

std::optional<ExportFileRole> ExportFileRoles::FromName(std::string_view name)
{
    for (const auto& [value, text] : Names)
    {
        if (text == name)
            return value;
    }
    return std::nullopt;
}

} // namespace RetroManager
