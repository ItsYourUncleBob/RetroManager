// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "GameNames/GameTitleKey.h"
#include "GameNames/GameTitleMatcher.h"
#include "GameNames/TitleTags.h"
#include "GameNames/TitleText.h"

using namespace RetroManager;

namespace
{

struct ScoreCase
{
    const char* a;
    const char* b;
    float score;
    const char* rule;
};

// Every rule of the matcher, one row each: made-up titles only.
const std::vector<ScoreCase>& Cases()
{
    static const std::vector<ScoreCase> cases = {
        {"Mystic Quest", "Mystic Quest", 1.0f, "the same title"},
        {"MYSTIC QUEST", "mystic quest", 1.0f, "case is ignored"},
        {"Mystic Quest (USA)", "Mystic Quest", 1.0f, "bracketed groups are removed"},
        {"Mystic Quest [!]", "Mystic Quest (Europe) (Rev 1)", 1.0f, "square and round brackets, several groups"},
        {"Mystic Quest {demo}", "Mystic Quest", 1.0f, "curly brackets"},
        {"Mystic Quest (USA", "Mystic Quest", 0.97f, "an unclosed bracket is a separator; usa is a noise word, but a word of the tokens"},
        {"Rock & Roll Racing", "Rock and Roll Racing", 1.0f, "& is and"},
        {"Hero's Quest", "Heros Quest", 1.0f, "apostrophes are removed"},
        {"Hero\xE2\x80\x99s Quest", "Heros Quest", 1.0f, "the typographic apostrophe too"},
        {"Pok\xC3\xA9mon Quest", "Pokemon Quest", 1.0f, "accents are removed"},
        {"Cr\xC3\xA8me Br\xC3\xBBl\xC3\xA9""e", "Creme Brulee", 1.0f, "several accents"},
        {"Mystic-Quest", "Mystic Quest", 1.0f, "punctuation is a separator"},
        {"Mystic Quest 2", "Mystic Quest II", 1.0f, "roman numerals are numbers"},
        {"Mystic Quest 3", "Mystic Quest III", 1.0f, "roman numeral iii"},
        {"Mystic Quest 4", "Mystic Quest IV", 1.0f, "roman numeral iv"},
        {"Mystic Quest 9", "Mystic Quest IX", 1.0f, "roman numeral ix"},
        {"Mystic Quest 14", "Mystic Quest XIV", 1.0f, "roman numeral xiv"},
        {"Mystic Quest 2", "Mystic Quest Two", 1.0f, "number words are numbers"},
        {"Mystic Quest 10", "Mystic Quest Ten", 1.0f, "number word ten"},
        {"Mystic Quest", "Mystic Quest 2", 0.0f, "a number the other lacks"},
        {"Mystic Quest 2", "Mystic Quest 3", 0.0f, "different numbers"},
        {"Mystic Quest II", "Mystic Quest III", 0.0f, "different roman numerals"},
        {"Mystic Quest I", "Mystic Quest", 0.0f, "i is not a numeral: it stays a word, so the identity differs"},
        {"Mystic Quest X", "Mystic Quest", 0.0f, "x is a sequel marker"},
        {"Mystic Quest Turbo", "Mystic Quest", 0.0f, "sequel marker turbo"},
        {"Super Mystic Quest", "Mystic Quest", 0.0f, "sequel marker super"},
        {"Mystic Quest Plus", "Mystic Quest Deluxe", 0.0f, "different sequel markers"},
        {"Mystic Quest Returns", "Mystic Quest Returns", 1.0f, "the same sequel marker"},
        {"Mystic Quest, The", "The Mystic Quest", 0.97f, "a trailing article against a leading one"},
        {"The Mystic Quest", "Mystic Quest", 0.97f, "an article only"},
        {"Quest of the Mystic", "Quest Mystic", 0.97f, "noise words only"},
        {"Quest Mystic", "Mystic Quest", 0.97f, "the same words in another order"},
        {"Mystic Quest - Dark Tower", "Mystic Quest", 0.90f, "one side has no subtitle"},
        {"Mystic Quest : Dark Tower", "Mystic Quest", 0.90f, "a spaced colon starts a subtitle"},
        {"Mystic Quest ~ Dark Tower", "Mystic Quest", 0.90f, "a spaced tilde starts a subtitle"},
        {"Mystic Quest \xE2\x80\x93 Dark Tower", "Mystic Quest", 0.90f, "an en dash starts a subtitle"},
        {"Mystic Quest \xE2\x80\x94 Dark Tower", "Mystic Quest", 0.90f, "an em dash starts a subtitle"},
        {"Mystic Quest: Dark Tower", "Mystic Quest", 0.0f, "a colon with no space before it does not split: the words differ"},
        {"Mystic Quest - Dark Tower", "Mystic Quest - Dark Castle", 0.72f + 0.20f * (2.0f * 1 / 4), "one shared subtitle word of two and two"},
        {"Mystic Quest - Dark Crystal Tower", "Mystic Quest - Dark Crystal Castle", 0.72f + 0.20f * (2.0f * 2 / 6), "two shared subtitle words of three and three"},
        {"Mystic Quest - Dark Tower", "Mystic Quest - Light Castle", 0.0f, "no shared subtitle word"},
        {"Mystic Quest - The", "Mystic Quest - Dark Tower", 0.90f, "a subtitle of noise words counts as none"},
        {"Mystic Quest - Dark Tower", "Mystic Quest - Dark Tower (USA)", 1.0f, "same subtitle"},
        {"Alpha Quest - Tower", "Beta Quest - Tower", 0.0f, "different main titles"},
        {"Mystic Quest / Dark Journey", "Dark Journey", 1.0f, "alternate titles: one of them matches"},
        {"Mystic Quest | Dark Journey", "Mystic Quest", 1.0f, "alternate titles split at a spaced bar"},
        {"Mystic/Quest", "Mystic Quest", 1.0f, "a slash without spaces does not split, it separates"},
        {"Rev Demo Beta", "Rev Demo Beta", 1.0f, "a title of noise words has tokens (same tokens)"},
        {"", "Mystic Quest", 0.0f, "an empty title"},
        {"\xE3\x83\x95\xE3\x82\xA1\xE3\x82\xA4\xE3\x83\x8A\xE3\x83\xAB", "\xE3\x83\x95\xE3\x82\xA1\xE3\x82\xA4\xE3\x83\x8A\xE3\x83\xAB", 0.0f,
         "a title with no ASCII letters has no tokens and matches nothing"},
        {"Mystic Quest \xE3\x83\x95", "Mystic Quest", 1.0f, "other scripts are separators"},
    };
    return cases;
}

} // namespace

TEST_CASE("GameTitleMatcher scores follow the rules of the old tool")
{
    for (const ScoreCase& c : Cases())
    {
        const std::string label = std::string(c.rule) + ": '" + c.a + "' against '" + c.b + "'";
        INFO(label);
        CHECK(GameTitleMatcher::Score(c.a, c.b) == doctest::Approx(c.score));
        CHECK(GameTitleMatcher::Score(c.b, c.a) == doctest::Approx(c.score));
    }
}

TEST_CASE("The match threshold and the low-confidence band")
{
    CHECK(GameTitleMatcher::MatchThreshold == doctest::Approx(0.72f));
    CHECK(GameTitleMatcher::LowConfidenceBelow == doctest::Approx(0.90f));
    // One shared word of a one-word and a six-word subtitle ("of" is a noise word): 0.72 + 0.2 * (2 * 1 / 7), a match but a low-confidence one.
    const float score = GameTitleMatcher::Score("Mystic Quest - Tower", "Mystic Quest - Tower of Many Dark Hidden Old Things");
    CHECK(score == doctest::Approx(0.72f + 0.2f * (2.0f / 7.0f)));
    CHECK(score >= GameTitleMatcher::MatchThreshold);
    CHECK(score < GameTitleMatcher::LowConfidenceBelow);
}

TEST_CASE("Tokenize folds, removes brackets and maps numbers")
{
    CHECK(GameTitleMatcher::Tokenize("Mega Man II (USA) [!]") == std::vector<std::string>{"mega", "man", "2"});
    CHECK(GameTitleMatcher::Tokenize("Pok\xC3\xA9mon  &  Friends") == std::vector<std::string>{"pokemon", "and", "friends"});
    CHECK(GameTitleMatcher::Tokenize("X-Men: Part I") == std::vector<std::string>{"x", "men", "part", "i"});
    CHECK(GameTitleMatcher::Tokenize("Level Twenty XX") == std::vector<std::string>{"level", "twenty", "20"});
    CHECK(GameTitleMatcher::Tokenize("(only a tag)").empty());
    CHECK(GameTitleMatcher::Tokenize("").empty());
    // Invalid UTF-8 bytes are separators.
    CHECK(GameTitleMatcher::Tokenize("Mega\xFF" "Man") == std::vector<std::string>{"mega", "man"});
    // A combining mark after a base letter is dropped.
    CHECK(GameTitleMatcher::Tokenize("Pokemo\xCC\x81n") == std::vector<std::string>{"pokemon"});
}

TEST_CASE("The word lists")
{
    for (const char* word : {"the", "of", "usa", "europe", "rev", "proto", "beta", "demo", "english"})
        CHECK(GameTitleMatcher::IsNoiseToken(word));
    for (const char* word : {"mario", "quest", "2"})
        CHECK_FALSE(GameTitleMatcher::IsNoiseToken(word));
    for (const char* word : {"super", "turbo", "plus", "returns", "x", "part", "vol", "jr"})
        CHECK(GameTitleMatcher::IsSequelMarker(word));
    for (const char* word : {"mario", "i", "v", "quest"})
        CHECK_FALSE(GameTitleMatcher::IsSequelMarker(word));
}

TEST_CASE("GameTitleKey parses alternates and keeps what the index is built from")
{
    GameTitleKey key;
    key.AddTitle("Mystic Quest / Dark Journey - Part 2 (USA)");
    key.AddTitle("Dark Journey - Part 2");
    REQUIRE(key.Variants().size() == 2);
    const GameTitleVariant& first = key.Variants()[0];
    CHECK(first.mainTokens == std::vector<std::string>{"mystic", "quest"});
    CHECK(first.subTokens.empty());
    const GameTitleVariant& second = key.Variants()[1];
    CHECK(second.mainTokens == std::vector<std::string>{"dark", "journey"});
    CHECK(second.subTokens == std::vector<std::string>{"part", "2"});
    CHECK(second.numberSig == std::vector<std::string>{"2"});
    CHECK(second.sequelMarkers == std::vector<std::string>{"part"});
    CHECK(second.identitySig == std::vector<std::string>{"2", "dark", "journey", "part"});
    CHECK(key.IdentityTokens() == std::vector<std::string>{"2", "dark", "journey", "mystic", "part", "quest"});
    key.AddTitle("   ");
    key.AddTitle("(only a tag)");
    CHECK(key.Variants().size() == 2);
    // Only the subtitle has words: it becomes the main title.
    GameTitleKey swapped;
    swapped.AddTitle("(Tag) - Mystic");
    CHECK(GameTitleKey().IsEmpty());
    GameTitleKey article;
    article.AddTitle("Quest Alpha, The");
    REQUIRE(article.Variants().size() == 1);
    CHECK(article.Variants()[0].allTokens == std::vector<std::string>{"quest", "alpha"});
    CHECK(GameTitleMatcher::Score(swapped, swapped) == doctest::Approx(1.0f));
}

TEST_CASE("TitleText normalises names for the LaunchBox keys")
{
    CHECK(TitleText::NormalizeName("Super Mario World (USA) (Rev 1)") == "super mario world");
    CHECK(TitleText::NormalizeName("Hero's Quest & Friends!") == "heros quest and friends");
    CHECK(TitleText::NormalizeName("Quest (a (b)") == "quest");
    CHECK(TitleText::NormalizeName("Quest (in the middle) Two") == "quest in the middle two");
    CHECK(TitleText::NormalizeName("  Spaced   Out  ") == "spaced out");
    CHECK(TitleText::NormalizeName("(only)").empty());
}

TEST_CASE("TitleTags reads regions and pre-release tags")
{
    TitleTagInfo info = TitleTags::Parse("Mystic Quest (USA, Europe) (Rev 1)");
    CHECK(info.regions == std::vector<RegionEnum>{RegionEnum::NorthAmerica, RegionEnum::Europe});
    CHECK_FALSE(info.preRelease);
    info = TitleTags::Parse("Mystic Quest (Japan) (Beta 2)");
    CHECK(info.regions == std::vector<RegionEnum>{RegionEnum::Japan});
    CHECK(info.preRelease);
    info = TitleTags::Parse("Mystic Quest [Proto]");
    CHECK(info.preRelease);
    CHECK(TitleTags::Parse("Mystic Quest (En,Fr,De)").regions.empty());
    CHECK(TitleTags::Parse("USA Europe Quest").regions.empty());
    CHECK(TitleTags::Parse("Mystic Quest (World)").regions == std::vector<RegionEnum>{RegionEnum::World});
    CHECK(TitleTags::ParseRegionCodes("us, eu").size() == 2);
    CHECK(TitleTags::ParseRegionCodes("jp") == std::vector<RegionEnum>{RegionEnum::Japan});
    const std::vector<RegionEnum> priority = {RegionEnum::World, RegionEnum::NorthAmerica, RegionEnum::Europe};
    CHECK(TitleTags::RegionRank({RegionEnum::Europe, RegionEnum::NorthAmerica}, priority) == 1);
    CHECK(TitleTags::RegionRank({RegionEnum::Japan}, priority) == 3);
    CHECK(TitleTags::RegionRank({}, priority) == 3);
    CHECK(TitleTags::RegionRank({RegionEnum::Japan}, {}) == 0);
}
