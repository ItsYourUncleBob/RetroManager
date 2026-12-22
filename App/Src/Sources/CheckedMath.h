#pragma once

#include <cstdint>
#include <limits>
#include <optional>

namespace RetroManager
{

// Arithmetic on sizes and offsets read from a disk image. The values come from files that may be damaged, so a product or
// sum that does not fit in 64 bits is a failure (empty result), never a wrap-around.
class CheckedMath
{
public:
    CheckedMath() = delete;

    [[nodiscard]] static std::optional<std::uint64_t> Add(std::uint64_t a, std::uint64_t b)
    {
        if (a > std::numeric_limits<std::uint64_t>::max() - b)
            return std::nullopt;
        return a + b;
    }

    [[nodiscard]] static std::optional<std::uint64_t> Multiply(std::uint64_t a, std::uint64_t b)
    {
        if (a != 0 && b > std::numeric_limits<std::uint64_t>::max() / a)
            return std::nullopt;
        return a * b;
    }
};

} // namespace RetroManager
