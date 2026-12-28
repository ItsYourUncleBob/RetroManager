#include "Scraper/Media/MissingMediaText.h"

#include <algorithm>
#include <format>

namespace RetroManager
{

std::string MissingMediaText::Mark(MediaPriority priority)
{
    switch (priority)
    {
    case MediaPriority::High:
        return " [H]";
    case MediaPriority::Medium:
        return " [M]";
    case MediaPriority::Low:
        return " [L]";
    }
    return {};
}

std::string MissingMediaText::ColorToken(MediaPriority priority)
{
    switch (priority)
    {
    case MediaPriority::High:
        return "@Error";
    case MediaPriority::Medium:
        return "@Warning";
    case MediaPriority::Low:
        return "@TextMuted";
    }
    return {};
}

std::string MissingMediaText::PriorityName(MediaPriority priority)
{
    switch (priority)
    {
    case MediaPriority::High:
        return "High";
    case MediaPriority::Medium:
        return "Medium";
    case MediaPriority::Low:
        return "Low";
    }
    return {};
}

std::string MissingMediaText::GameTooltip(std::vector<MissingSlot> slots)
{
    if (slots.empty())
        return {};
    std::stable_sort(slots.begin(), slots.end(), [](const MissingSlot& a, const MissingSlot& b) { return static_cast<int>(a.priority) > static_cast<int>(b.priority); });
    std::string text = "Missing: ";
    for (std::size_t i = 0; i < slots.size(); ++i)
        text += std::format("{}{} ({})", i == 0 ? "" : ", ", slots[i].name, PriorityName(slots[i].priority));
    return text;
}

std::string MissingMediaText::SystemTooltip(std::size_t high, std::size_t medium, std::size_t low)
{
    const std::size_t total = high + medium + low;
    if (total == 0)
        return {};
    std::string text = std::format("{} {} miss media:", total, total == 1 ? "game" : "games");
    bool first = true;
    const std::pair<std::size_t, const char*> parts[] = {{high, "High"}, {medium, "Medium"}, {low, "Low"}};
    for (const auto& [count, name] : parts)
    {
        if (count == 0)
            continue;
        text += std::format("{} {} {}", first ? "" : ",", count, name);
        first = false;
    }
    return text;
}

} // namespace RetroManager
