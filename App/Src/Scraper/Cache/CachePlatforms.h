#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "Systems/RetroSystemTable.h"

namespace RetroManager
{

// The old platform integers of the cache and the system ids of RetroManager (the CacheId of each system in Systems.json). The stores keep
// the integer, whatever it is; this maps it to and from the id when a system is needed.
class CachePlatforms
{
public:
    CachePlatforms() = delete;

    // The id of the system with this cache id; nullopt for 0 (the old "Unknown") and for integers no system has.
    [[nodiscard]] static std::optional<std::string> SystemIdOf(const RetroSystemTable& table, std::int32_t platform);
    // The cache id of the system with this id; nullopt when the table has no such system.
    [[nodiscard]] static std::optional<std::int32_t> PlatformOf(const RetroSystemTable& table, std::string_view systemId);
    // The system id when there is one, else "#<number>" (for output that must name every record).
    [[nodiscard]] static std::string Label(const RetroSystemTable* table, std::int32_t platform);
};

} // namespace RetroManager
