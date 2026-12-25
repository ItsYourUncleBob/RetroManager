#include "GameNames/GameTitleKey.h"

#include <algorithm>
#include <set>

#include "GameNames/GameTitleMatcher.h"
#include "GameNames/TitleText.h"

namespace RetroManager
{

namespace
{

using Tokens = std::vector<std::string>;

std::string_view Trim(std::string_view text)
{
    while (!text.empty() && TitleText::IsSpace(text.front()))
        text.remove_prefix(1);
    while (!text.empty() && TitleText::IsSpace(text.back()))
        text.remove_suffix(1);
    return text;
}

// ", The" at the end: ",\s*(the|a|an|le|la|los|las|el|die|der|das)\s*$", any case.
std::string_view StripTrailingArticle(std::string_view text)
{
    static const std::set<std::string, std::less<>> articles = {"the", "a", "an", "le", "la", "los", "las", "el", "die", "der", "das"};
    const std::size_t comma = text.rfind(',');
    if (comma == std::string_view::npos)
        return text;
    if (!articles.contains(TitleText::Lower(Trim(text.substr(comma + 1)))))
        return text;
    return text.substr(0, comma);
}

// Splits at "\s+/\s+" and "\s+\|\s+".
std::vector<std::string_view> SplitAlternates(std::string_view text)
{
    std::vector<std::string_view> parts;
    std::size_t start = 0;
    std::size_t i = 0;
    while (i < text.size())
    {
        if (!TitleText::IsSpace(text[i]))
        {
            ++i;
            continue;
        }
        std::size_t run = i;
        while (run < text.size() && TitleText::IsSpace(text[run]))
            ++run;
        if (run + 1 < text.size() && (text[run] == '/' || text[run] == '|') && TitleText::IsSpace(text[run + 1]))
        {
            std::size_t end = run + 1;
            while (end < text.size() && TitleText::IsSpace(text[end]))
                ++end;
            parts.push_back(text.substr(start, i - start));
            start = end;
            i = end;
        }
        else
            i = run;
    }
    parts.push_back(text.substr(start));
    return parts;
}

// The first "\s+[:\-<en dash><em dash>~]\s+": the span of the match.
bool FindSubtitleSeparator(std::string_view text, std::size_t& begin, std::size_t& end)
{
    std::size_t i = 0;
    while (i < text.size())
    {
        if (!TitleText::IsSpace(text[i]))
        {
            ++i;
            continue;
        }
        std::size_t run = i;
        while (run < text.size() && TitleText::IsSpace(text[run]))
            ++run;
        std::size_t length = 0;
        if (run < text.size() && (text[run] == ':' || text[run] == '-' || text[run] == '~'))
            length = 1;
        else if (run + 2 < text.size() && static_cast<unsigned char>(text[run]) == 0xE2 && static_cast<unsigned char>(text[run + 1]) == 0x80 &&
                 (static_cast<unsigned char>(text[run + 2]) == 0x93 || static_cast<unsigned char>(text[run + 2]) == 0x94))
            length = 3;
        if (length != 0 && run + length < text.size() && TitleText::IsSpace(text[run + length]))
        {
            std::size_t after = run + length;
            while (after < text.size() && TitleText::IsSpace(text[after]))
                ++after;
            begin = i;
            end = after;
            return true;
        }
        i = run;
    }
    return false;
}

Tokens SortedUnique(const Tokens& tokens, bool (*keep)(std::string_view))
{
    Tokens result;
    for (const std::string& token : tokens)
    {
        if (keep(token))
            result.push_back(token);
    }
    std::ranges::sort(result);
    result.erase(std::ranges::unique(result).begin(), result.end());
    return result;
}

bool IsNumberToken(std::string_view token)
{
    return !token.empty() && std::ranges::all_of(token, [](char c) { return c >= '0' && c <= '9'; });
}
bool IsNotNoise(std::string_view token)
{
    return !GameTitleMatcher::IsNoiseToken(token);
}

} // namespace

void GameTitleKey::AddTitle(std::string_view rawTitle)
{
    const std::string_view whole = StripTrailingArticle(Trim(rawTitle));
    if (Trim(whole).empty())
        return;
    for (const std::string_view rawAlternate : SplitAlternates(whole))
    {
        const std::string_view alternate = Trim(rawAlternate);
        if (alternate.empty())
            continue;
        std::string_view part0 = alternate;
        std::string_view part1;
        std::size_t begin = 0;
        std::size_t end = 0;
        if (FindSubtitleSeparator(alternate, begin, end))
        {
            part0 = alternate.substr(0, begin);
            part1 = alternate.substr(end);
        }
        GameTitleVariant variant;
        variant.mainTokens = GameTitleMatcher::Tokenize(part0);
        variant.subTokens = GameTitleMatcher::Tokenize(part1);
        if (variant.mainTokens.empty() && !variant.subTokens.empty())
            std::swap(variant.mainTokens, variant.subTokens);
        if (variant.mainTokens.empty())
            continue;
        variant.allTokens = variant.mainTokens;
        variant.allTokens.insert(variant.allTokens.end(), variant.subTokens.begin(), variant.subTokens.end());
        variant.numberSig = Tokens();
        for (const std::string& token : variant.allTokens)
        {
            if (IsNumberToken(token))
                variant.numberSig.push_back(token);
        }
        std::ranges::sort(variant.numberSig);
        variant.identitySig = SortedUnique(variant.allTokens, IsNotNoise);
        variant.mainIdentitySig = SortedUnique(variant.mainTokens, IsNotNoise);
        variant.sequelMarkers = SortedUnique(variant.allTokens, GameTitleMatcher::IsSequelMarker);
        bool duplicate = false;
        for (const GameTitleVariant& existing : m_variants)
            duplicate = duplicate || (existing.allTokens == variant.allTokens && existing.subTokens == variant.subTokens);
        if (!duplicate)
            m_variants.push_back(std::move(variant));
    }
}

void GameTitleKey::AddTitles(const std::vector<std::string>& rawTitles)
{
    for (const std::string& title : rawTitles)
        AddTitle(title);
}

std::vector<std::string> GameTitleKey::IdentityTokens() const
{
    std::set<std::string> seen;
    for (const GameTitleVariant& variant : m_variants)
        seen.insert(variant.identitySig.begin(), variant.identitySig.end());
    return Tokens(seen.begin(), seen.end());
}

} // namespace RetroManager
