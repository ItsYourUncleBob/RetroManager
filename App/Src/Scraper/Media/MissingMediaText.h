#pragma once

#include <optional>
#include <string>
#include <vector>

#include "Data/RetroEnums.h"

namespace RetroManager
{

// The words of the missing-media badges of the project tree, without a window: the short mark and its palette token by the worst priority, and the
// tooltip texts. No instances.
class MissingMediaText
{
public:
    MissingMediaText() = delete;

    // " [H]", " [M]", " [L]" (a space first, as a suffix of the row's name).
    [[nodiscard]] static std::string Mark(MediaPriority priority);
    // The theme's tokens: "@Error" for High, "@Warning" for Medium, "@TextMuted" for Low.
    [[nodiscard]] static std::string ColorToken(MediaPriority priority);
    // "High", "Medium", "Low".
    [[nodiscard]] static std::string PriorityName(MediaPriority priority);

    struct MissingSlot
    {
        std::string name;
        MediaPriority priority = MediaPriority::Low;
    };
    // "Missing: Box Front (High), Screenshot (Low)": the slots, worst priority first and each priority in configuration order.
    [[nodiscard]] static std::string GameTooltip(std::vector<MissingSlot> slots);
    // "3 games miss media: 1 High, 2 Low" (the games that are included).
    [[nodiscard]] static std::string SystemTooltip(std::size_t high, std::size_t medium, std::size_t low);
};

} // namespace RetroManager
