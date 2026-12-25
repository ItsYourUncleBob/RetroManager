#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace RetroManager
{

// The text rules under the title matcher (UTF-8 in, ASCII out). What the old tool did with Qt (NFKD, case folding) is done here with a
// table: the accented letters of Latin-1 Supplement and Latin Extended-A lose their accent, combining marks are dropped, ASCII letters
// are lower-cased, and every other non-ASCII character (Greek, Cyrillic, Japanese, ligatures such as the German sharp s, the Danish o
// with a stroke) becomes a separator. A title that is only such characters has no tokens and matches nothing; that is what the old tool did
// too (its non-alphanumeric rule removed them). Docs/Design/Curation.md lists the rules.
class TitleText
{
public:
    TitleText() = delete;

    // The folded text: accents removed, ASCII lower case, apostrophes (' and U+2019) removed, "&" written " and ", any other ASCII kept,
    // anything else non-ASCII a space. Invalid UTF-8 bytes count as separators.
    static std::string Fold(std::string_view utf8);

    // Removes every bracketed group "(...)", "[...]" or "{...}" (an opening bracket up to the next closing bracket of any kind) and writes
    // a space in its place; an opening bracket with no closing one after it stays.
    static std::string RemoveBrackets(std::string_view text);

    // The runs of [a-z0-9] of the text (already folded).
    static std::vector<std::string> SplitWords(std::string_view folded);

    // The key LaunchBox names are looked up by: folded, trailing "(...)" groups removed, everything but letters and digits a single space.
    static std::string NormalizeName(std::string_view utf8);

    // ASCII helpers.
    static std::string Lower(std::string_view text);
    static bool IsSpace(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v'; }
};

} // namespace RetroManager
