#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "GameNames/GameTitleVariant.h"

namespace RetroManager
{

// A game title, with the alternate titles it is known by, parsed into variants that GameTitleMatcher::Score compares. Built once per
// name (parsing is the expensive part) and compared many times.
class GameTitleKey
{
public:
    GameTitleKey() = default;

    // Adds a raw title: trims it, drops a trailing ", The" style article, splits it into alternates at " / " and " | ", splits each at the
    // first spaced ":", "-", en dash, em dash or "~" into main title and subtitle, and tokenizes both. An alternate with no tokens is
    // skipped, and so is one that equals an earlier variant.
    void AddTitle(std::string_view rawTitle);
    void AddTitles(const std::vector<std::string>& rawTitles);

    bool IsEmpty() const { return m_variants.empty(); }
    const std::vector<GameTitleVariant>& Variants() const { return m_variants; }

    // The distinct non-noise tokens of every variant, sorted (what an inverted index is built from).
    std::vector<std::string> IdentityTokens() const;

private:
    std::vector<GameTitleVariant> m_variants;
};

} // namespace RetroManager
