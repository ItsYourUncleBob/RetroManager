#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "JsonValue.h"

namespace RetroManager
{

// The old tools' `RetroEnums::PlatformEnum`: the 40 values the old project files may name (0 Unknown, 1 3ds ... 39 MasterSystem), in the old order.
// The number is the cache id of the system in the system table (the first 39 reproduce this numbering, which a test pins), so a platform becomes a
// system through `RetroSystemTable::FindByCacheId`. No instances.
class LegacyPlatforms
{
public:
    LegacyPlatforms() = delete;

    static constexpr int Count = 40;

    // The enumerator without its 'k' ("GameCube"); empty for a number out of range.
    [[nodiscard]] static std::string_view Name(int number);
    // The number of an old value, a name ("kGameCube", "gamecube", any case) or a number; nothing when it is not one of the 40 (Unknown is 0).
    [[nodiscard]] static std::optional<int> Number(const GenericData::JsonValue* value);
    [[nodiscard]] static std::optional<int> NumberOfName(std::string_view name);
};

} // namespace RetroManager
