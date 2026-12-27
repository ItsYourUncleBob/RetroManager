#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace RetroManagerTests
{

// A small made-up LaunchBox dump (fictional games), and a zip of it, for the tests of the LaunchBox scraper classes.
//
// Games (DatabaseID: name, platform): 1 "Mystic Quest" and 2 "Mystic Quest: Dark Tower" on "Test Console"; 3 "Popeye (Fruit Machine)" and 4 "Popeye
// (Nintendo)" on "Arcade" (alternate name "Popeye" of 4); 5 "Star Raiders" and 6 "Star Raiders (Europe)" on "Test Console" (6 comes first in the
// file); 7 "Cosmic Pinball" and 8 "Dragon Drop" on "Arcade"; 9 "Mystic Quest" on "Other Console". Files.xml: ROM "Dragdrop" is "Dragon Drop (World set 1)",
// ROM "popeye" is "Popeye", ROM "nogame" a game that is not there, and a row of another platform.
class TestLaunchBoxData
{
public:
    TestLaunchBoxData() = delete;

    static std::string MetadataXml();
    static std::string FilesXml();
    static std::string MameXml();
    // The three files written into a folder.
    static void Write(const std::filesystem::path& folder);
    // A zip of the three files (some entries deflated, some stored).
    static std::vector<std::byte> Zip();
    // The same zip as a text, for a fake HTTP body.
    static std::string ZipText();
};

} // namespace RetroManagerTests
