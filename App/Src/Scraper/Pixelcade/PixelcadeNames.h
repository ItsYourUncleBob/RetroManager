#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace RetroManager
{

// The text rules of the Pixelcade matcher, ported from the old tool's normalizeForMatch and fuzzyScore (BatoceraManager, Gather Pixelcade Marquees). The
// thresholds of the matcher (0.85, 0.5) were tuned on this score, so it is kept as it was and not replaced by GameTitleMatcher (whose scores jump from 0 to
// 0.72). The folding is TitleText's. No instances.
class PixelcadeNames
{
public:
    PixelcadeNames() = delete;

    // Lower case, accents folded, bracketed groups removed, every run of other characters one space, trimmed ("Mystic Quest (USA) [!]" -> "mystic quest").
    [[nodiscard]] static std::string Normalize(std::string_view text);
    // How well `entry` (a game's name, normalised) fits `candidate` (the name part of a marquee file, normalised): 0 when either is empty; 1 when equal;
    // 0.70 + 0.14 x length ratio (always below the confident threshold; the old tool gave 0.85 and more) when the candidate starts with the entry and a space; 0.65 + 0.15 x ratio when the entry is a whole-word part of the
    // candidate; else 0.40 x the share of the entry's words the candidate has (never reaches 0.5, the lowest score the matcher accepts).
    [[nodiscard]] static double FuzzyScore(std::string_view entry, std::string_view candidate);
    // The words of a normalised text.
    [[nodiscard]] static std::vector<std::string> Words(std::string_view normalized);
};

} // namespace RetroManager
