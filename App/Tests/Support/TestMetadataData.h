#pragma once

#include <filesystem>
#include <string>

namespace RetroManagerTests
{

// Made-up text metadata for the tests of Scrape Metadata (fictional games): ScreenScraper answers and a LaunchBox dump with text. No instances.
class TestMetadataData
{
public:
    TestMetadataData() = delete;

    // The members of one `jeu` as a jeuInfos answer with the account blocks and the echoed request line around it (the credentials of
    // TestScreenScraperAnswers, so a test can look for a leak). `members` is the inside of the jeu object after its id.
    [[nodiscard]] static std::string Answer(const std::string& gameId, const std::string& members);
    // A game with everything: names jp/us/eu, synopsis fr/en, note 17, dates jp (year) / us (year-month) / eu (full), developer, publisher, players "1-2",
    // genres (Platform; Action in en and fr), a family. `title` is the us name.
    [[nodiscard]] static std::string FullAnswer(const std::string& gameId, const std::string& title);

    // A Metadata.xml (fictional games on "Test Console"): 1 "Mystic Quest" with all the text, 2 "Zeta Quest" with a release year and a developer only,
    // 3 "Lone Star" with no text, 4 "Quiet Game" with a rating of 0 and a bad date, 5 "Arcade Pair" with the same text twice (the first record counts).
    [[nodiscard]] static std::string MetadataXml();
    // Writes MetadataXml, an empty Files.xml and Mame.xml into the folder.
    static void WriteLaunchBox(const std::filesystem::path& folder);
};

} // namespace RetroManagerTests
