#include "GameNames/GameTitleMatcher.h"

#include <algorithm>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>

#include "GameNames/TitleText.h"

namespace RetroManager
{

namespace
{

const std::unordered_set<std::string_view>& NoiseTokens()
{
    static const std::unordered_set<std::string_view> tokens = {
        "the",   "a",       "an",      "le",       "la",     "les",     "el",    "los",   "das",     "der",     "die",  "of",     "and",   "in",
        "on",    "to",      "for",     "de",       "du",     "des",     "da",    "usa",   "europe",  "japan",   "world", "wor",   "eur",   "jpn",
        "jp",    "us",      "uk",      "ntsc",     "pal",    "asia",    "korea", "brazil", "france", "germany", "spain", "italy",  "en",    "fr",
        "ja",    "rev",     "ver",     "version",  "set",    "proto",   "prototype", "unl", "beta",  "demo",    "sample", "bootleg", "alt", "alternate",
        "hack",  "translation", "english"};
    return tokens;
}

const std::unordered_set<std::string_view>& SequelMarkerTokens()
{
    static const std::unordered_set<std::string_view> tokens = {
        "returns", "revenge", "remix",   "turbo",   "deluxe",  "plus",    "advance", "dx",      "gold",     "championship", "tournament", "super",
        "hyper",   "neo",     "new",     "next",    "ex",      "zero",    "origins", "begins",  "remastered", "arrange",  "special",    "reloaded",
        "part",    "vol",     "volume",  "chapter", "episode", "sequel",  "again",   "forever", "jr",       "junior",       "sr",         "ii",
        "iii",     "iv",      "vi",      "vii",     "viii",    "ix",      "x"};
    return tokens;
}

// "i", "v" and "x" are left out on purpose: too ambiguous as words, and "x" must stay a sequel marker.
const std::unordered_map<std::string_view, std::string_view>& NumberWords()
{
    static const std::unordered_map<std::string_view, std::string_view> map = {
        {"ii", "2"},    {"iii", "3"},  {"iv", "4"},   {"vi", "6"},    {"vii", "7"},  {"viii", "8"}, {"ix", "9"},   {"xi", "11"},  {"xii", "12"},
        {"xiii", "13"}, {"xiv", "14"}, {"xv", "15"},  {"xvi", "16"},  {"xvii", "17"}, {"xviii", "18"}, {"xix", "19"}, {"xx", "20"}, {"one", "1"},
        {"two", "2"},   {"three", "3"}, {"four", "4"}, {"five", "5"}, {"six", "6"},  {"seven", "7"}, {"eight", "8"}, {"nine", "9"}, {"ten", "10"}};
    return map;
}

using Tokens = std::vector<std::string>;

std::set<std::string> NonNoiseSet(const Tokens& tokens)
{
    std::set<std::string> set;
    for (const std::string& token : tokens)
    {
        if (!GameTitleMatcher::IsNoiseToken(token))
            set.insert(token);
    }
    return set;
}

// The comparison of two variants whose sequel markers are equal.
float Compare(const GameTitleVariant& a, const GameTitleVariant& b)
{
    if (a.numberSig != b.numberSig)
        return 0.0f; // numbers are identity
    if (a.identitySig == b.identitySig)
        return a.allTokens == b.allTokens ? 1.0f : 0.97f; // the same words, or a reordering or an article or region word of difference
    if (a.mainIdentitySig != b.mainIdentitySig)
        return 0.0f; // different main titles are different games
    if (a.subTokens.empty() || b.subTokens.empty())
        return 0.90f; // one side just leaves the subtitle out
    const std::set<std::string> setA = NonNoiseSet(a.subTokens);
    const std::set<std::string> setB = NonNoiseSet(b.subTokens);
    if (setA.empty() || setB.empty())
        return 0.90f;
    std::size_t shared = 0;
    for (const std::string& token : setA)
        shared += setB.contains(token) ? 1 : 0;
    if (shared == 0)
        return 0.0f;
    return 0.72f + 0.20f * (2.0f * static_cast<float>(shared) / static_cast<float>(setA.size() + setB.size()));
}

} // namespace

bool GameTitleMatcher::IsNoiseToken(std::string_view token)
{
    return NoiseTokens().contains(token);
}

bool GameTitleMatcher::IsSequelMarker(std::string_view token)
{
    return SequelMarkerTokens().contains(token);
}

std::vector<std::string> GameTitleMatcher::Tokenize(std::string_view text)
{
    std::vector<std::string> tokens = TitleText::SplitWords(TitleText::RemoveBrackets(TitleText::Fold(text)));
    for (std::string& token : tokens)
    {
        const auto found = NumberWords().find(token);
        if (found != NumberWords().end())
            token = std::string(found->second);
    }
    return tokens;
}

float GameTitleMatcher::Score(const GameTitleKey& a, const GameTitleKey& b)
{
    float best = 0.0f;
    for (const GameTitleVariant& va : a.Variants())
    {
        for (const GameTitleVariant& vb : b.Variants())
        {
            if (va.sequelMarkers != vb.sequelMarkers)
                continue; // a hard gate
            best = std::max(best, Compare(va, vb));
        }
    }
    return best;
}

float GameTitleMatcher::Score(std::string_view a, std::string_view b)
{
    GameTitleKey keyA;
    keyA.AddTitle(a);
    GameTitleKey keyB;
    keyB.AddTitle(b);
    return Score(keyA, keyB);
}

} // namespace RetroManager
