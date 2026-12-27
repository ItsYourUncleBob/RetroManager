// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <atomic>
#include <fstream>
#include <string>

#include "GDFakeHttpClient.h"
#include "Scraper/LaunchBox/LaunchBoxDownloadTask.h"
#include "Scraper/LaunchBox/LaunchBoxDownloader.h"
#include "Scraper/LaunchBox/LaunchBoxFiles.h"
#include "Support/TestBytes.h"
#include "Support/TestFolder.h"
#include "Support/TestLaunchBoxData.h"
#include "Support/TestZipWriter.h"

using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

std::string Read(const std::filesystem::path& file)
{
    std::ifstream in(file, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

void Write(const std::filesystem::path& file, const std::string& text)
{
    std::filesystem::create_directories(file.parent_path());
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out << text;
}

GenericData::GDHttpResponse Ok(std::string body)
{
    GenericData::GDHttpResponse response;
    response.status = 200;
    response.body = std::move(body);
    return response;
}

GenericData::GDHttpResponse Status(int status)
{
    GenericData::GDHttpResponse response;
    response.status = status;
    response.body = "an error page";
    return response;
}

// An old set in the folder, to see that it is left alone.
void WriteOldSet(const std::filesystem::path& folder)
{
    Write(folder / "Metadata.xml", "old metadata");
    Write(folder / "Mame.xml", "old mame");
    Write(folder / "Files.xml", "old files");
}

bool OldSetIntact(const std::filesystem::path& folder)
{
    return Read(folder / "Metadata.xml") == "old metadata" && Read(folder / "Mame.xml") == "old mame" && Read(folder / "Files.xml") == "old files";
}

// Nothing but the three files may be left in the folder: no side zip, no .part.
bool NoLeftovers(const std::filesystem::path& folder)
{
    for (const auto& entry : std::filesystem::directory_iterator(folder))
    {
        const std::string name = entry.path().filename().string();
        if (name != "Metadata.xml" && name != "Mame.xml" && name != "Files.xml")
            return false;
    }
    return true;
}

} // namespace

TEST_CASE("The LaunchBox dump is downloaded, unpacked and replaces the old files")
{
    TestFolder folder("LbDownload");
    WriteOldSet(folder.Path());
    GenericData::GDFakeHttpClient client;
    client.QueueResponse(Ok(TestLaunchBoxData::ZipText()));
    LaunchBoxProgress progress;

    const auto result = LaunchBoxDownloader::Download(client, folder.Path(), &progress, nullptr);
    REQUIRE_MESSAGE(result.has_value(), (result ? "" : result.error().ToString()));
    CHECK(result->zipBytes == TestLaunchBoxData::ZipText().size());
    CHECK(result->unpacked == std::vector<std::string>{"Metadata.xml", "Mame.xml", "Files.xml"});
    CHECK(Read(folder.Path() / "Metadata.xml") == TestLaunchBoxData::MetadataXml());
    CHECK(Read(folder.Path() / "Mame.xml") == TestLaunchBoxData::MameXml());
    CHECK(Read(folder.Path() / "Files.xml") == TestLaunchBoxData::FilesXml());
    CHECK(NoLeftovers(folder.Path()));
    CHECK(progress.Phase() == LaunchBoxPhase::Done);

    // The request is the dump's address, with the program's plain name and nothing else of ours.
    const auto requests = client.Requests();
    REQUIRE(requests.size() == 1);
    CHECK(requests[0].url == "https://gamesdb.launchbox-app.com/Metadata.zip");
    CHECK(requests[0].userAgent == "RetroManager");
    CHECK(requests[0].headers.empty());

    const LaunchBoxFiles::Status status = LaunchBoxFiles::StatusOf(folder.Path());
    CHECK(status.usable);
    CHECK(status.metadataSize == TestLaunchBoxData::MetadataXml().size());
    CHECK(std::chrono::system_clock::now() - status.date < std::chrono::hours(1));
}

TEST_CASE("A folder with no usable set says so")
{
    TestFolder folder("LbStatus");
    CHECK_FALSE(LaunchBoxFiles::StatusOf(folder.Path()).usable);
    CHECK_FALSE(LaunchBoxFiles::StatusOf(folder.Path() / "missing").usable);
    Write(folder.Path() / "Metadata.xml", "");
    CHECK_FALSE(LaunchBoxFiles::StatusOf(folder.Path()).usable);
    Write(folder.Path() / "Metadata.xml", "<LaunchBox/>");
    CHECK(LaunchBoxFiles::StatusOf(folder.Path()).usable);
}

TEST_CASE("A download into a folder that does not exist yet creates it, and Mame.xml and Files.xml are optional")
{
    TestFolder folder("LbDownloadNew");
    const std::filesystem::path target = folder.Path() / "cache" / "LaunchBox";
    GenericData::GDFakeHttpClient client;
    client.QueueResponse(Ok(TestBytes::ToText(TestZipWriter::SingleEntry("Metadata.xml", TestBytes::FromText("<LaunchBox/>"), true))));
    const auto result = LaunchBoxDownloader::Download(client, target, nullptr, nullptr);
    REQUIRE(result.has_value());
    CHECK(result->unpacked == std::vector<std::string>{"Metadata.xml"});
    CHECK(Read(target / "Metadata.xml") == "<LaunchBox/>");
}

TEST_CASE("A server error, a failed connection and a cancel leave the old files as they were")
{
    TestFolder folder("LbDownloadFails");
    WriteOldSet(folder.Path());
    {
        GenericData::GDFakeHttpClient client;
        client.QueueResponse(Status(404));
        const auto result = LaunchBoxDownloader::Download(client, folder.Path(), nullptr, nullptr);
        REQUIRE_FALSE(result.has_value());
        CHECK(result.error().Message().find("404") != std::string_view::npos);
        CHECK_FALSE(LaunchBoxDownloader::IsCancelled(result.error()));
        CHECK(OldSetIntact(folder.Path()));
        CHECK(NoLeftovers(folder.Path()));
    }
    {
        GenericData::GDFakeHttpClient client;
        client.QueueError(GenericData::Error("the connection was reset"));
        const auto result = LaunchBoxDownloader::Download(client, folder.Path(), nullptr, nullptr);
        REQUIRE_FALSE(result.has_value());
        CHECK(OldSetIntact(folder.Path()));
        CHECK(NoLeftovers(folder.Path()));
    }
    {
        GenericData::GDFakeHttpClient client;
        client.QueueResponse(Ok(TestLaunchBoxData::ZipText()));
        std::atomic<bool> cancel{true};
        const auto result = LaunchBoxDownloader::Download(client, folder.Path(), nullptr, &cancel);
        REQUIRE_FALSE(result.has_value());
        CHECK(LaunchBoxDownloader::IsCancelled(result.error()));
        CHECK(OldSetIntact(folder.Path()));
        CHECK(NoLeftovers(folder.Path()));
    }
}

TEST_CASE("A cancel while unpacking removes what was written and keeps the old files")
{
    TestFolder folder("LbUnpackCancel");
    WriteOldSet(folder.Path());
    const std::filesystem::path zip = folder.Path() / "dump.zip";
    Write(zip, TestLaunchBoxData::ZipText());
    std::atomic<bool> cancel{true};
    const auto result = LaunchBoxDownloader::Unpack(zip, folder.Path(), nullptr, &cancel);
    REQUIRE_FALSE(result.has_value());
    CHECK(LaunchBoxDownloader::IsCancelled(result.error()));
    CHECK(OldSetIntact(folder.Path()));
    std::filesystem::remove(zip);
    CHECK(NoLeftovers(folder.Path()));
}

TEST_CASE("A damaged dump is refused as a whole: the old set stays and nothing is left behind")
{
    TestFolder folder("LbDownloadBad");
    WriteOldSet(folder.Path());
    {
        // Not a zip at all.
        GenericData::GDFakeHttpClient client;
        client.QueueResponse(Ok("this is not a zip file, just text that went wrong on the way"));
        CHECK_FALSE(LaunchBoxDownloader::Download(client, folder.Path(), nullptr, nullptr).has_value());
        CHECK(OldSetIntact(folder.Path()));
        CHECK(NoLeftovers(folder.Path()));
    }
    {
        // Cut off in the middle.
        GenericData::GDFakeHttpClient client;
        client.QueueResponse(Ok(TestLaunchBoxData::ZipText().substr(0, TestLaunchBoxData::ZipText().size() / 2)));
        CHECK_FALSE(LaunchBoxDownloader::Download(client, folder.Path(), nullptr, nullptr).has_value());
        CHECK(OldSetIntact(folder.Path()));
        CHECK(NoLeftovers(folder.Path()));
    }
    {
        // The last file (Files.xml, stored) has a flipped byte: its CRC-32 fails after Metadata.xml and Mame.xml were written, and then
        // all of it is dropped.
        std::vector<TestZipItem> items;
        items.push_back(TestZipItem{"Metadata.xml", TestBytes::FromText(TestLaunchBoxData::MetadataXml()), false, false});
        items.push_back(TestZipItem{"Files.xml", TestBytes::FromText(TestLaunchBoxData::FilesXml()), false, false});
        std::vector<std::byte> zip = TestZipWriter::Build(items);
        const std::string files = TestLaunchBoxData::FilesXml();
        const std::string text = TestBytes::ToText(zip);
        const std::size_t at = text.find(files);
        REQUIRE(at != std::string::npos);
        zip[at + 20] = static_cast<std::byte>(static_cast<unsigned char>(zip[at + 20]) ^ 0x01);
        GenericData::GDFakeHttpClient client;
        client.QueueResponse(Ok(TestBytes::ToText(zip)));
        const auto result = LaunchBoxDownloader::Download(client, folder.Path(), nullptr, nullptr);
        CHECK_FALSE(result.has_value());
        CHECK(OldSetIntact(folder.Path()));
        CHECK(NoLeftovers(folder.Path()));
    }
    {
        // A dump with no Metadata.xml.
        GenericData::GDFakeHttpClient client;
        client.QueueResponse(Ok(TestBytes::ToText(TestZipWriter::SingleEntry("Files.xml", TestBytes::FromText("<LaunchBox/>")))));
        const auto result = LaunchBoxDownloader::Download(client, folder.Path(), nullptr, nullptr);
        REQUIRE_FALSE(result.has_value());
        CHECK(result.error().Message().find("Metadata.xml") != std::string_view::npos);
        CHECK(OldSetIntact(folder.Path()));
        CHECK(NoLeftovers(folder.Path()));
    }
}

TEST_CASE("The download task reports success, a failure and a cancel as data")
{
    TestFolder folder("LbDownloadTask");
    {
        auto client = std::make_shared<GenericData::GDFakeHttpClient>();
        client->QueueResponse(Ok(TestLaunchBoxData::ZipText()));
        auto progress = std::make_shared<LaunchBoxProgress>();
        LaunchBoxDownloadTask task(client, folder.Path(), progress, std::make_shared<std::atomic<bool>>(false));
        task.Run();
        CHECK(task.Succeeded());
        CHECK(task.Error().empty());
        CHECK(task.Result().unpacked.size() == 3);
        CHECK(progress->Phase() == LaunchBoxPhase::Done);
    }
    {
        auto client = std::make_shared<GenericData::GDFakeHttpClient>();
        client->QueueResponse(Status(503));
        LaunchBoxDownloadTask task(client, folder.Path(), nullptr, std::make_shared<std::atomic<bool>>(false));
        task.Run();
        CHECK_FALSE(task.Succeeded());
        CHECK_FALSE(task.WasCancelled());
        CHECK(task.Error().find("503") != std::string::npos);
    }
    {
        auto client = std::make_shared<GenericData::GDFakeHttpClient>();
        client->QueueResponse(Ok(TestLaunchBoxData::ZipText()));
        LaunchBoxDownloadTask task(client, folder.Path(), nullptr, std::make_shared<std::atomic<bool>>(true));
        task.Run();
        CHECK_FALSE(task.Succeeded());
        CHECK(task.WasCancelled());
    }
}
