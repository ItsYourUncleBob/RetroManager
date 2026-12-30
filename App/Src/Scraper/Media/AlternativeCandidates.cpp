#include "Scraper/Media/AlternativeCandidates.h"

#include <utility>

namespace RetroManager
{

AlternativeCandidates::AlternativeCandidates(std::string currentUrl, std::string currentCrc) : m_current{std::move(currentUrl), std::move(currentCrc)} {}

bool AlternativeCandidates::Same(const Key& a, const Key& b)
{
    return (!a.url.empty() && a.url == b.url) || (!a.crc.empty() && a.crc == b.crc);
}

bool AlternativeCandidates::Add(std::string_view url, std::string_view crc)
{
    Key key{std::string(url), std::string(crc)};
    if (Same(m_current, key))
        return false;
    for (const Key& other : m_others)
        if (Same(other, key))
            return false;
    m_others.push_back(std::move(key));
    return true;
}

} // namespace RetroManager
