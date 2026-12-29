#include "Support/TestMetadataData.h"

#include <fstream>

#include "Support/TestScreenScraperAnswers.h"

namespace RetroManagerTests
{

std::string TestMetadataData::Answer(const std::string& gameId, const std::string& members)
{
    return R"({"header":{"APIversion":"2.0","commandRequested":")" + TestScreenScraperAnswers::EchoedCommand() + R"(","success":"true","error":""},)"
           R"("response":{"serveurs":{"cpu1":"10"},"ssuser":{"id":")" + std::string(TestScreenScraperAnswers::UserName) +
           R"(","niveau":"3","maxthreads":"4"},"jeu":{"id":")" + gameId + R"(","systeme":{"id":"4","text":"Example System"})" + (members.empty() ? "" : "," + members) +
           R"(,"medias":[]}}})";
}

std::string TestMetadataData::FullAnswer(const std::string& gameId, const std::string& title)
{
    return Answer(gameId,
                  R"("noms":[{"region":"jp","text":"Japan )" + title + R"("},{"region":"us","text":")" + title + R"("},{"region":"eu","text":"Europe )" + title + R"("}],)"
                  R"("synopsis":[{"langue":"fr","text":"Un jeu invente."},{"langue":"en","text":"A made-up game &amp; more.\r\nSecond line\r\n"}],)"
                  R"("note":{"text":"17"},)"
                  R"("dates":[{"region":"jp","text":"1993"},{"region":"us","text":"1994-03"},{"region":"eu","text":"1994-06-23"}],)"
                  R"("developpeur":{"id":"1","text":"Example Works"},"editeur":{"id":"2","text":"Fictional Games"},"joueurs":{"text":"1-2"},)"
                  R"("genres":[{"id":"1","noms":[{"langue":"en","text":"Platform"},{"langue":"fr","text":"Plateforme"}]},)"
                  R"({"id":"2","noms":[{"langue":"en","text":"Action"},{"langue":"fr","text":"Action"}]}],)"
                  R"("familles":[{"id":"1","noms":[{"langue":"en","text":"Example Series"}]}])");
}

std::string TestMetadataData::MetadataXml()
{
    std::string xml = "<?xml version=\"1.0\" standalone=\"yes\"?>\n<LaunchBox>\n";
    xml += "  <Game><Name>Mystic Quest</Name><DatabaseID>1</DatabaseID><Platform>Test Console</Platform>"
           "<Overview>A made-up quest.&#10;Second line &amp; more</Overview><ReleaseDate>1994-03-05T00:00:00-08:00</ReleaseDate><ReleaseYear>1994</ReleaseYear>"
           "<Developer>Example Works</Developer><Publisher>Fictional Games</Publisher><Genres>Action;Adventure;Action</Genres><MaxPlayers>2</MaxPlayers>"
           "<CommunityRating>4.0</CommunityRating><CommunityRatingCount>50</CommunityRatingCount></Game>\n";
    xml += "  <Game><Name>Zeta Quest</Name><DatabaseID>2</DatabaseID><Platform>Test Console</Platform><ReleaseYear>1996</ReleaseYear>"
           "<Developer>Zeta Team</Developer></Game>\n";
    xml += "  <Game><Name>Lone Star</Name><DatabaseID>3</DatabaseID><Platform>Test Console</Platform></Game>\n";
    xml += "  <Game><Name>Quiet Game</Name><DatabaseID>4</DatabaseID><Platform>Test Console</Platform><ReleaseDate>0001-01-01T00:00:00</ReleaseDate>"
           "<CommunityRating>0</CommunityRating><MaxPlayers>0</MaxPlayers><Overview>Only a description.</Overview></Game>\n";
    xml += "  <Game><Name>Arcade Pair</Name><DatabaseID>5</DatabaseID><Platform>Test Console</Platform><Developer>First Maker</Developer></Game>\n";
    xml += "  <Game><Name>Arcade Pair</Name><DatabaseID>5</DatabaseID><Platform>Test Console</Platform><Developer>Second Maker</Developer></Game>\n";
    xml += "</LaunchBox>\n";
    return xml;
}

void TestMetadataData::WriteLaunchBox(const std::filesystem::path& folder)
{
    std::filesystem::create_directories(folder);
    const std::pair<const char*, std::string> files[] = {
        {"Metadata.xml", MetadataXml()},
        {"Mame.xml", "<?xml version=\"1.0\" standalone=\"yes\"?>\n<LaunchBox>\n</LaunchBox>\n"},
        {"Files.xml", "<?xml version=\"1.0\" standalone=\"yes\"?>\n<LaunchBox>\n</LaunchBox>\n"}};
    for (const auto& [name, text] : files)
    {
        std::ofstream out(folder / name, std::ios::binary | std::ios::trunc);
        out << text;
    }
}

} // namespace RetroManagerTests
