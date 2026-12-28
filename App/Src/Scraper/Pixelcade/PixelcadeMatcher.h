#pragma once

#include <string_view>

#include "Scraper/Pixelcade/PixelcadeIndex.h"
#include "Scraper/Pixelcade/PixelcadeMatch.h"

namespace RetroManager
{

// Finds the marquee file of a game among the files of its system (plan 5.7). The score of a file:
//   1     its ROM part is exactly the game's ROM file name without its extension;
//   0.95  its ROM part and the game's ROM name (or its title) are equal once normalised (PixelcadeNames::Normalize);
//   else  the best PixelcadeNames::FuzzyScore of the normalised ROM name and of the normalised title against the file's normalised ROM part.
// The best score wins; equal scores go to the shorter file name, then to the alphabetically first. Pure and thread-safe over an immutable index. A
// system without a Pixelcade id has no match. No instances.
class PixelcadeMatcher
{
public:
    PixelcadeMatcher() = delete;

    // The old tool's thresholds.
    static constexpr double ConfidentMin = 0.85;
    static constexpr double QuestionableMin = 0.5;

    // `romFileName`: the game's ROM file name or path (the folders and the last extension are dropped); `title`: the game's name.
    [[nodiscard]] static PixelcadeMatch Match(const PixelcadeIndex& index, std::string_view pixelcadeId, std::string_view romFileName, std::string_view title);
    // "confident", "questionable", "none".
    [[nodiscard]] static const char* KindName(PixelcadeMatch::Kind kind);
};

} // namespace RetroManager
