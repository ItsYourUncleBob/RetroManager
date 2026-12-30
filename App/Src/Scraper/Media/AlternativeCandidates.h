#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace RetroManager
{

// The one rule of "does this slot have alternatives?": the pictures that could be offered for a slot, each once, leaving out the picture the slot shows
// now. A picture is identified as the Alternatives dialog identifies it (AlternativesCollector::SamePicture): the same non-empty source URL, or the same
// non-empty CRC; a candidate with neither is its own picture. The icon of a cell (AlternativeCounts), the "Has Alternatives" filter of Bulk Classify and the
// HasAlternatives value a scrape stores (ScrapeAlternativesPass) all count through AlternativeSlotCheck, which uses this class, so they cannot drift apart:
// they read the same three sources (the media cache, ScreenScraper's stored answer, LaunchBox's index), each on its own thread.
class AlternativeCandidates
{
public:
    // `currentUrl` / `currentCrc`: the picture the slot shows now (both empty when it shows none, or one that no source offers: a local image).
    AlternativeCandidates(std::string currentUrl, std::string currentCrc);

    // Offers a candidate. True when it is a picture other than the current one that was not offered before.
    bool Add(std::string_view url, std::string_view crc);
    // How many pictures other than the current one were offered.
    [[nodiscard]] std::size_t Others() const { return m_others.size(); }
    [[nodiscard]] bool Any() const { return !m_others.empty(); }

private:
    struct Key
    {
        std::string url;
        std::string crc;
    };
    [[nodiscard]] static bool Same(const Key& a, const Key& b);

    Key m_current;
    std::vector<Key> m_others;
};

} // namespace RetroManager
