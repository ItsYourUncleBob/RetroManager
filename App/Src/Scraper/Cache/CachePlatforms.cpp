#include "Scraper/Cache/CachePlatforms.h"

#include <format>

namespace RetroManager
{

std::optional<std::string> CachePlatforms::SystemIdOf(const RetroSystemTable& table, std::int32_t platform)
{
    const RetroSystemInfo* info = platform > 0 ? table.FindByCacheId(platform) : nullptr;
    if (info == nullptr)
        return std::nullopt;
    return info->id;
}

std::optional<std::int32_t> CachePlatforms::PlatformOf(const RetroSystemTable& table, std::string_view systemId)
{
    const RetroSystemInfo* info = table.Find(systemId);
    if (info == nullptr)
        return std::nullopt;
    return info->cacheId;
}

std::string CachePlatforms::Label(const RetroSystemTable* table, std::int32_t platform)
{
    if (table != nullptr)
        if (std::optional<std::string> id = SystemIdOf(*table, platform))
            return *id;
    return std::format("#{}", platform);
}

} // namespace RetroManager
