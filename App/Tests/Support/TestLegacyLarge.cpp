#include "Support/TestLegacyLarge.h"

#include <format>
#include <fstream>
#include <string>
#include <vector>

namespace RetroManagerTests
{

namespace
{

void WriteGame(std::ofstream& out, std::size_t system, std::size_t index, bool first)
{
    const std::string name = std::format("Made Up Game {} {}", system, index);
    out << (first ? "" : ",") << std::format(
        R"({{"$type":"BatoceraGame","GDEName":"{0}","UniqueId":"0x{1:016x}","ChildOrderVal":"{2}","CreatedBy":"tester","IsChildListDirty":"false",
"Name":"{0}","RomPath":"./{0}.rom","IsIncluded":"{3}","MakeFavorite":"false","MakeKidGame":"false","OurRanking":-1,
"Description":"A made-up game number {2} of system {4}, with a description that is long enough to be a realistic size for a text field.",
"Rating":0.6,"ReleaseDate":"19950312","Developer":"Example Dev","Publisher":"Example Pub","Genre":"Action","GenreId":1,"Players":"1-2",
"Language":"en","Region":"us","PlayMode":"Single","Family":"Family","SortName":"{0}","Tags":"a,b","ScreenScraperId":{2},"GameId":{2},
"Crc32":"AABBCCDD","Md5":"0123456789abcdef0123456789abcdef","CheevosHash":"","CheevosId":0,"IsFavorite":"false","IsHidden":"false",
"IsKidGame":"false","PlayCount":0,"LastPlayed":"","GameTime":0,"MultiDisk":"",
"ImagePath":"media/images/{0}.png","ThumbnailPath":"media/thumbs/{0}.png","MarqueePath":"media/marquees/{0}.png","VideoPath":"media/videos/{0}.mp4"}})",
        name, 0x100000 + system * 100000 + index, index, (index % 10 == 0) ? "true" : "false", system);
}

} // namespace

RetroManager::LegacyImportRequest TestLegacyLarge::Write(const std::filesystem::path& folder, const RetroManager::RetroSystemTable& table,
                                                         std::size_t systems, std::size_t gamesPerSystem)
{
    std::filesystem::create_directories(folder);
    RetroManager::LegacyImportRequest request;
    request.batoceraFile = folder / "Large.batoceraproj";
    request.scraperFile = folder / "Large.scraperproj";
    request.projectFolder = folder / "Imported";
    request.projectName = "Imported";

    std::vector<const RetroManager::RetroSystemInfo*> chosen;
    for (const RetroManager::RetroSystemInfo& info : table.Systems())
    {
        if (chosen.size() < systems && info.cacheId >= 1 && info.cacheId <= 39)
            chosen.push_back(&info);
    }

    {
        std::ofstream out(request.batoceraFile, std::ios::binary);
        out << R"({"$type":"BatoceraProject","GDEName":"Large","ProjectName":"Large","Children":[)";
        for (std::size_t s = 0; s < chosen.size(); ++s)
        {
            out << (s == 0 ? "" : ",") << R"({"$type":"BatoceraSystem","GDEName":")" << chosen[s]->id << R"(","IsIncluded":"true","Children":[)";
            for (std::size_t g = 0; g < gamesPerSystem; ++g)
                WriteGame(out, s, g, g == 0);
            out << "]}";
        }
        out << "]}\n";
    }
    {
        std::ofstream out(request.scraperFile, std::ios::binary);
        out << R"({"$type":"RetroScraperProject","GDEName":"Large","ImageCacheRoot":"D:/Example/cache","Children":[{"$type":"ScrapedData","GDEName":"Scraped","Children":[)";
        for (std::size_t s = 0; s < chosen.size(); ++s)
        {
            out << (s == 0 ? "" : ",") << std::format(R"({{"$type":"RetroScraperSystem","GDEName":"{0}","System":{1},"Children":[)", chosen[s]->id, chosen[s]->cacheId);
            for (std::size_t g = 0; g < gamesPerSystem; ++g)
            {
                // Matched games come in the reverse order of the games, so a search from the front would be slow.
                const std::size_t index = gamesPerSystem - 1 - g;
                const std::string name = std::format("Made Up Game {} {}", s, index);
                out << (g == 0 ? "" : ",") << std::format(
                    R"({{"$type":"RetroScraperGame","GDEName":"{0}","RomPath":".\\{0}.rom","GameName":"{0}","ScreenScraperGameId":"{1}","Children":[)", name, index);
                const char* kinds[3] = {"kBoxFront", "kMarquee", "kScreenshot"};
                for (int m = 0; m < 3; ++m)
                    out << (m == 0 ? "" : ",") << std::format(
                        R"({{"$type":"RetroScraperGameMedia","GDEName":"{0}","MediaType":"{0}","Source":"kScreenScraper","SourceUrl":"https://example.invalid/{1}/{0}.png","Crc":"1234abcd","Region":"us","StorageLocation":"{1}/{0}.png","FileSize":"0x0000000000001000","Locked":"false","HasAlternatives":"false"}})",
                        kinds[m], name);
                out << "]}";
            }
            out << "]}";
        }
        out << "]}]}\n";
    }
    return request;
}

} // namespace RetroManagerTests
