#include "Systems/BiosHeadingMatch.h"

namespace RetroManager
{

std::string BiosHeadingMatch::Key(std::string_view text)
{
    const std::size_t first = text.find_first_not_of(" \t\r\n");
    if (first == std::string_view::npos)
        return {};
    const std::size_t last = text.find_last_not_of(" \t\r\n");
    std::string key(text.substr(first, last - first + 1));
    for (char& c : key)
    {
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    }
    return key;
}

bool BiosHeadingMatch::MatchesListName(const RetroSystemInfo& system, std::string_view key)
{
    for (const std::string& name : system.biosListNames)
    {
        if (Key(name) == key)
            return true;
    }
    return false;
}

bool BiosHeadingMatch::Matches(const RetroSystemInfo& system, std::string_view key)
{
    if (key.empty())
        return false;
    return MatchesListName(system, key) || Key(system.displayName) == key || Key(system.id) == key;
}

} // namespace RetroManager
