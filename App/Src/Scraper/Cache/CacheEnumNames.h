#pragma once

#include <cstdint>
#include <string>

namespace RetroManager
{

// The names of the enum integers the cache stores (GameImageMediaType, SystemImageMediaType, MediaSource), for file names and for output.
// An integer no enum entry has (a file written by a newer program) is returned as "#<number>".
class CacheEnumNames
{
public:
    CacheEnumNames() = delete;

    [[nodiscard]] static std::string GameMediaType(std::int32_t value);
    [[nodiscard]] static std::string SystemMediaType(std::int32_t value);
    [[nodiscard]] static std::string Source(std::int32_t value);
};

} // namespace RetroManager
