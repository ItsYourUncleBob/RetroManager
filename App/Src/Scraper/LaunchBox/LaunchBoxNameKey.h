#pragma once

#include <string>
#include <string_view>

namespace RetroManager
{

// The key under which the scraper finds a LaunchBox game by name, ported rule for rule from the old scraper (LaunchBoxMetadataIndex::
// NormalizeName), so that the same games match as before. It is NOT the normalisation of the name index of the list filter
// (TitleText::NormalizeName, which folds accents, removes apostrophes and turns every other symbol into a space): the filter wants fuzzy
// matches, the scraper wants the exact ones the old tool had. Docs/Design/LaunchBox.md lists the differences.
//
// The rules, in order: lower-case (Latin-1, Latin Extended-A, Greek and Cyrillic letters; other characters unchanged, as far as Qt's toLower
// went in practice), trim, remove trailing "(...)" groups (as many as there are), replace each of : ! ? ; , with a space, collapse every run
// of white space to one space and trim.
class LaunchBoxNameKey
{
public:
    LaunchBoxNameKey() = delete;

    // The key of a UTF-8 name. `strippedParenSuffix` (optional) is set to true when a trailing "(...)" group was removed: an exact title ranks
    // above a stripped one when two games share a key.
    [[nodiscard]] static std::string Normalise(std::string_view utf8, bool* strippedParenSuffix = nullptr);

    // "platform|normalised name", the key of the game table.
    [[nodiscard]] static std::string GameKey(std::string_view platform, std::string_view normalisedName);

    // The text in lower case by the rules above (what the old tool did to the ROM file names of Files.xml).
    [[nodiscard]] static std::string Lower(std::string_view utf8);

    // The ROM base name the arcade table is asked for: the file name of a path up to its first '.', in lower case (the old QFileInfo::baseName).
    [[nodiscard]] static std::string RomBaseName(std::string_view romPath);
};

} // namespace RetroManager
