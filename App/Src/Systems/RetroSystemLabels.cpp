#include "Systems/RetroSystemLabels.h"

#include <algorithm>
#include <cctype>

namespace RetroManager
{

namespace
{

std::string Lower(std::string_view text)
{
    std::string lowered(text);
    std::ranges::transform(lowered, lowered.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return lowered;
}

bool NameLess(const RetroSystemInfo* a, const RetroSystemInfo* b)
{
    const std::string nameA = Lower(a->displayName);
    const std::string nameB = Lower(b->displayName);
    return nameA != nameB ? nameA < nameB : a->id < b->id;
}

bool CategoryLess(const RetroSystemInfo* a, const RetroSystemInfo* b)
{
    return a->category != b->category ? a->category < b->category : NameLess(a, b);
}

} // namespace

std::string RetroSystemLabels::Label(const RetroSystemInfo& info)
{
    return info.displayName + " (" + info.id + ")";
}

std::string RetroSystemLabels::Label(const RetroSystemTable& table, std::string_view id)
{
    if (id.empty())
        return std::string(NoneLabel);
    if (const RetroSystemInfo* info = table.Find(id))
        return Label(*info);
    return std::string(id) + " " + std::string(UnknownMarker);
}

std::vector<const RetroSystemInfo*> RetroSystemLabels::SortedByName(const RetroSystemTable& table)
{
    std::vector<const RetroSystemInfo*> sorted;
    for (const RetroSystemInfo& info : table.Systems())
        sorted.push_back(&info);
    std::ranges::sort(sorted, NameLess);
    return sorted;
}

std::vector<const RetroSystemInfo*> RetroSystemLabels::SortedByCategory(const RetroSystemTable& table)
{
    std::vector<const RetroSystemInfo*> sorted;
    for (const RetroSystemInfo& info : table.Systems())
        sorted.push_back(&info);
    std::ranges::sort(sorted, CategoryLess);
    return sorted;
}

std::string_view RetroSystemLabels::CategoryTitle(RetroSystemCategory category)
{
    switch (category)
    {
    case RetroSystemCategory::Console:
        return "Consoles";
    case RetroSystemCategory::Handheld:
        return "Handhelds";
    case RetroSystemCategory::Computer:
        return "Computers";
    case RetroSystemCategory::Arcade:
        return "Arcade";
    case RetroSystemCategory::Engine:
        return "Engines";
    }
    return "Other";
}

bool RetroSystemLabels::Matches(const RetroSystemInfo& info, std::string_view searchText)
{
    const std::string haystack = Lower(info.displayName + " " + info.id + " " + info.manufacturer);
    std::size_t pos = 0;
    while (pos < searchText.size())
    {
        const std::size_t end = searchText.find(' ', pos);
        const std::string_view word = searchText.substr(pos, end == std::string_view::npos ? std::string_view::npos : end - pos);
        if (!word.empty() && haystack.find(Lower(word)) == std::string::npos)
            return false;
        if (end == std::string_view::npos)
            break;
        pos = end + 1;
    }
    return true;
}

} // namespace RetroManager
