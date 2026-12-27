// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <optional>
#include <string>

#include "Scraper/Cache/ScrapeCacheLock.h"
#include "Support/TestFolder.h"

using namespace RetroManager;
using RetroManagerTests::TestFolder;

namespace fs = std::filesystem;

namespace
{

// The lock, or nothing with the error text in `message`.
std::optional<ScrapeCacheLock> Take(const fs::path& root, std::string& message)
{
    std::expected<ScrapeCacheLock, GenericData::Error> lock = ScrapeCacheLock::Acquire(root);
    if (!lock)
    {
        message = std::string(lock.error().Message());
        return std::nullopt;
    }
    message.clear();
    return std::move(*lock);
}

} // namespace

TEST_CASE("A second lock on the same cache fails with a clear error; a released lock can be taken again")
{
    TestFolder folder("CacheLock");
    const fs::path root = folder.Path() / "cache";
    std::string message;
    std::optional<ScrapeCacheLock> first = Take(root, message);
    REQUIRE(first.has_value());
    CHECK(fs::exists(root / ".retromanager.lock"));

    CHECK_FALSE(Take(root, message).has_value());
    CHECK(message.find("in use by another RetroManager process") != std::string::npos);
    CHECK(message.find("process id") != std::string::npos);

    // A different cache is not affected.
    CHECK(Take(folder.Path() / "other", message).has_value());

    first.reset();
    CHECK_FALSE(fs::exists(root / ".retromanager.lock"));
    CHECK(Take(root, message).has_value());
}

TEST_CASE("A lock that was moved is still held")
{
    TestFolder folder("CacheLockMove");
    std::string message;
    std::optional<ScrapeCacheLock> first = Take(folder.Path(), message);
    REQUIRE(first.has_value());
    ScrapeCacheLock moved = std::move(*first);
    first.reset();
    CHECK_FALSE(Take(folder.Path(), message).has_value());
}

TEST_CASE("A lock file left behind by a crashed process does not block")
{
    TestFolder folder("CacheLockStale");
    {
        std::ofstream file(folder.Path() / ".retromanager.lock");
        file << "99999 and some older longer text";
    }
    std::string message;
    std::optional<ScrapeCacheLock> lock = Take(folder.Path(), message);
    REQUIRE(lock.has_value());
    CHECK_FALSE(Take(folder.Path(), message).has_value());
}
