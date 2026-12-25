#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "GameNames/GameTitleKey.h"

namespace RetroManager
{

// How alike two game titles are, ported from the old tool's GameTitleMatcher (rules in Docs/Design/Curation.md). The score is 0 (different
// games), or from 0.72 to 1 (the same game): 1 for the same tokens in the same order; 0.97 for the same words in another order or
// differing in articles and region words only; 0.90 when the main titles agree and one has no subtitle; 0.72 to 0.92 when the subtitles share
// words. Different numbers (sequel numbers, roman numerals, number words), or different sequel markers ("Super", "Turbo", "Plus"...) always
// score 0.
class GameTitleMatcher
{
public:
    GameTitleMatcher() = delete;

    // Scores at or above this are a match.
    static constexpr float MatchThreshold = 0.72f;
    // A match by title that scores below this is shown as low confidence (the old tool logged those as "soft name match").
    static constexpr float LowConfidenceBelow = 0.90f;

    // The best score over every variant pair of the two keys (0 for an empty key).
    [[nodiscard]] static float Score(const GameTitleKey& a, const GameTitleKey& b);
    // Parses both titles and scores them.
    [[nodiscard]] static float Score(std::string_view a, std::string_view b);

    // The words of a title: folded (TitleText::Fold), bracketed groups removed, split into [a-z0-9] runs, roman numerals (ii to xx, but not
    // i, v and x) and the number words one to ten written as digits.
    [[nodiscard]] static std::vector<std::string> Tokenize(std::string_view text);
    // Articles, region and release words ("the", "of", "usa", "rev", "proto"...): not part of a title's identity.
    [[nodiscard]] static bool IsNoiseToken(std::string_view token);
    // Words that make a different game of the same name ("super", "turbo", "plus", "returns"...); both titles must have the same ones.
    [[nodiscard]] static bool IsSequelMarker(std::string_view token);
};

} // namespace RetroManager
