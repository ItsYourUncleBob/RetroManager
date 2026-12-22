// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <algorithm>
#include <fstream>
#include <string>
#include <vector>

#include "FileUtil.h"
#include "Hashing/RomIndex.h"
#include "Hashing/RomIndexLocation.h"
#include "Support/TestFolder.h"

using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

RomIndexEntry MakeEntry(const std::string& path, std::uint64_t size, std::int64_t time, bool zip = false)
{
    RomIndexEntry entry;
    entry.relativePath = path;
    entry.size = size;
    entry.modifiedTime = time;
    entry.hash.fileSize = size;
    entry.hash.hashes.size = zip ? size * 3 : size;
    entry.hash.hashes.crc32 = "0a1b2c3d";
    entry.hash.hashes.md5 = "0123456789abcdef0123456789abcdef";
    entry.hash.hashes.sha1 = "0123456789abcdef0123456789abcdef01234567";
    entry.hash.hashed = zip ? RomHashedPart::ZipEntry : RomHashedPart::File;
    entry.hash.entryName = zip ? "Inner \xE3\x82\xB2.sfc" : "";
    return entry;
}

void Write(const std::filesystem::path& file, const std::string& text)
{
    std::filesystem::create_directories(file.parent_path());
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out << text;
}

std::vector<std::string> Names(const std::filesystem::path& folder)
{
    std::vector<std::string> names;
    for (const auto& item : std::filesystem::recursive_directory_iterator(folder))
        names.push_back(item.path().lexically_relative(folder).generic_string());
    std::ranges::sort(names);
    return names;
}

} // namespace

TEST_CASE("an index survives a save and a load")
{
    TestFolder folder("IndexRoundTrip");
    const std::filesystem::path file = folder.Path() / "Index" / "RomIndex.json";
    RomIndex index;
    index.Update(MakeEntry("snes/Example Quest.sfc", 1000, 1700000000));
    index.Update(MakeEntry("snes/Packed \xC3\xA9.zip", 500, 1700000001, true));
    index.Update(MakeEntry("nes/Sample.nes", 0, 0));
    CHECK(index.IsDirty());
    REQUIRE(index.Save(file).has_value());
    CHECK_FALSE(index.IsDirty());

    const auto loaded = RomIndex::Load(file);
    REQUIRE_MESSAGE(loaded.has_value(), loaded.error().ToString());
    CHECK_FALSE(loaded->IsDirty());
    REQUIRE(loaded->Size() == 3);
    const RomIndexEntry* plain = loaded->Lookup("snes/Example Quest.sfc", 1000, 1700000000);
    REQUIRE(plain != nullptr);
    CHECK(plain->hash.hashes.sha1 == "0123456789abcdef0123456789abcdef01234567");
    CHECK(plain->hash.hashed == RomHashedPart::File);
    CHECK(plain->hash.fileSize == 1000);
    const RomIndexEntry* zip = loaded->Lookup("snes/Packed \xC3\xA9.zip", 500, 1700000001);
    REQUIRE(zip != nullptr);
    CHECK(zip->hash.hashed == RomHashedPart::ZipEntry);
    CHECK(zip->hash.entryName == "Inner \xE3\x82\xB2.sfc");
    CHECK(zip->hash.hashes.size == 1500);
    CHECK(loaded->Lookup("nes/Sample.nes", 0, 0) != nullptr);

    // The text starts with the envelope and is the same every time.
    const std::string text = index.ToText();
    CHECK(text.starts_with("{\"$format\":\"RetroManager.RomIndex\",\"$formatVersion\":1,\"files\":["));
    CHECK(loaded->ToText() == text);
    // Sorted by path.
    CHECK(text.find("nes/Sample.nes") < text.find("snes/Example Quest.sfc"));
}

TEST_CASE("a lookup hits only with the same size and time")
{
    RomIndex index;
    index.Update(MakeEntry("snes/A.sfc", 1000, 5000));
    CHECK(index.Lookup("snes/A.sfc", 1000, 5000) != nullptr);
    CHECK(index.Lookup("snes/A.sfc", 1001, 5000) == nullptr);
    CHECK(index.Lookup("snes/A.sfc", 1000, 5001) == nullptr);
    CHECK(index.Lookup("snes/a.sfc", 1000, 5000) == nullptr);
    CHECK(index.Lookup("snes/B.sfc", 1000, 5000) == nullptr);

    // An update replaces the entry.
    RomIndexEntry changed = MakeEntry("snes/A.sfc", 2000, 6000);
    changed.hash.hashes.crc32 = "ffffffff";
    index.Update(changed);
    CHECK(index.Size() == 1);
    CHECK(index.Lookup("snes/A.sfc", 1000, 5000) == nullptr);
    REQUIRE(index.Lookup("snes/A.sfc", 2000, 6000) != nullptr);
    CHECK(index.Lookup("snes/A.sfc", 2000, 6000)->hash.hashes.crc32 == "ffffffff");

    index.Update(MakeEntry("snes/B.sfc", 1, 1));
    index.Update(MakeEntry("snes/C.sfc", 1, 1));
    CHECK(index.RemoveAllExcept({"snes/B.sfc"}) == 2);
    CHECK(index.Size() == 1);
    CHECK(index.Remove("snes/B.sfc"));
    CHECK_FALSE(index.Remove("snes/B.sfc"));
    CHECK(index.Size() == 0);
}

TEST_CASE("a missing index file is an empty index")
{
    TestFolder folder("IndexMissing");
    const auto loaded = RomIndex::Load(folder.Path() / "Nothing.json");
    REQUIRE(loaded.has_value());
    CHECK(loaded->Size() == 0);
    std::string warning = "x";
    const RomIndex again = RomIndex::LoadOrEmpty(folder.Path() / "Nothing.json", warning);
    CHECK(warning.empty());
    CHECK(again.Size() == 0);
}

TEST_CASE("a damaged index is ignored with a warning and replaced at the next save")
{
    TestFolder folder("IndexDamaged");
    const std::filesystem::path file = folder.Path() / "RomIndex.json";
    const std::vector<std::string> damaged = {
        "this is not json",
        "",
        "[1, 2, 3]",
        R"({"$format":"Something.Else","$formatVersion":1,"files":[]})",
        R"({"$format":"RetroManager.RomIndex","$formatVersion":2,"files":[]})",
        R"({"$format":"RetroManager.RomIndex","$formatVersion":1})",
        R"({"$format":"RetroManager.RomIndex","$formatVersion":1,"files":[{"path":"a","size":1}]})",
        R"({"$format":"RetroManager.RomIndex","$formatVersion":1,"files":[{"path":"a","size":-1,"time":1,"hashedSize":1,"crc32":"a","md5":"b","sha1":"c","hashed":"file"}]})",
        R"({"$format":"RetroManager.RomIndex","$formatVersion":1,"files":[{"path":"a","size":1,"time":1,"hashedSize":1,"crc32":"a","md5":"b","sha1":"c","hashed":"zipEntry"}]})",
        R"({"$format":"RetroManager.RomIndex","$formatVersion":1,"files":[{"path":"a","size":1,"time":1,"hashedSize":1,"crc32":"a","md5":"b","sha1":"c","hashed":"odd"}]})",
        R"({"$format":"RetroManager.RomIndex","$formatVersion":1,"files":[)",
    };
    for (const std::string& text : damaged)
    {
        INFO(text);
        Write(file, text);
        const auto strict = RomIndex::Load(file);
        REQUIRE_FALSE(strict.has_value());
        CHECK(strict.error().ToString().find("RomIndex.json") != std::string::npos);

        std::string warning;
        RomIndex index = RomIndex::LoadOrEmpty(file, warning);
        CHECK_FALSE(warning.empty());
        CHECK(index.Size() == 0);
        CHECK(index.IsDirty());
        // The next save replaces it.
        index.Update(MakeEntry("snes/A.sfc", 1, 1));
        REQUIRE(index.Save(file).has_value());
        const auto fixed = RomIndex::Load(file);
        REQUIRE(fixed.has_value());
        CHECK(fixed->Size() == 1);
    }
}

TEST_CASE("a save is atomic: a failed save leaves the old file and no temporary file is left")
{
    TestFolder folder("IndexAtomic");
    const std::filesystem::path file = folder.Path() / "RomIndex.json";
    RomIndex index;
    index.Update(MakeEntry("snes/A.sfc", 1, 1));
    REQUIRE(index.Save(file).has_value());
    CHECK(Names(folder.Path()) == std::vector<std::string>{"RomIndex.json"});
    const std::string original = GenericData::FileUtil::ReadTextFile(file).value();

    // The temporary file cannot be written (a folder is in its place): the save fails and the old index is still there, whole.
    std::filesystem::create_directory(folder.Path() / "RomIndex.json.tmp");
    index.Update(MakeEntry("snes/B.sfc", 2, 2));
    const auto failed = index.Save(file);
    CHECK_FALSE(failed.has_value());
    CHECK(index.IsDirty());
    CHECK(GenericData::FileUtil::ReadTextFile(file).value() == original);
    const auto stillGood = RomIndex::Load(file);
    REQUIRE(stillGood.has_value());
    CHECK(stillGood->Size() == 1);
    std::filesystem::remove(folder.Path() / "RomIndex.json.tmp");

    REQUIRE(index.Save(file).has_value());
    CHECK(Names(folder.Path()) == std::vector<std::string>{"RomIndex.json"});
    CHECK(RomIndex::Load(file)->Size() == 2);
}

TEST_CASE("the index is kept in a writable folder source, else beside the project")
{
    TestFolder folder("IndexLocation");
    const std::filesystem::path source = folder.Path() / "share";
    const std::filesystem::path project = folder.Path() / "Project";
    std::filesystem::create_directories(source);
    const RomIndexLocation location;

    // A writable folder: in the source; the probe left nothing behind.
    const auto inSource = location.ForFolderSource(source, project, "source-1");
    CHECK(inSource.inSource);
    CHECK(inSource.file == source / ".retromanager" / "RomIndex.json");
    CHECK(inSource.reason.empty());
    CHECK(Names(folder.Path()) == std::vector<std::string>{"share"});
    CHECK_FALSE(std::filesystem::exists(project));

    // After a save there is the folder and the file only.
    RomIndex index;
    index.Update(MakeEntry("snes/A.sfc", 1, 1));
    REQUIRE(index.Save(inSource.file).has_value());
    CHECK(Names(source) == std::vector<std::string>{".retromanager", ".retromanager/RomIndex.json"});
    // A probe on a folder that already has the index leaves it alone.
    CHECK(location.ForFolderSource(source, project, "source-1").inSource);
    CHECK(Names(source) == std::vector<std::string>{".retromanager", ".retromanager/RomIndex.json"});

    // A folder that cannot be written (a file is where ".retromanager" would be, a failure that does not need special rights).
    const std::filesystem::path blocked = folder.Path() / "blocked";
    std::filesystem::create_directories(blocked);
    Write(blocked / ".retromanager", "in the way");
    const auto beside = location.ForFolderSource(blocked, project, "source-2");
    CHECK_FALSE(beside.inSource);
    CHECK(beside.file == project / ".retromanager" / "RomIndex" / "source-2.json");
    CHECK(beside.reason.find("cannot be written") != std::string::npos);
    CHECK(Names(blocked) == std::vector<std::string>{".retromanager"});

    // A folder that does not exist cannot be written either.
    CHECK_FALSE(location.ForFolderSource(folder.Path() / "gone", project, "source-3").inSource);

    // The setting turns writing into sources off.
    const RomIndexLocation never(false);
    CHECK_FALSE(never.MayWriteIntoSource());
    const auto off = never.ForFolderSource(source, project, "source-1");
    CHECK_FALSE(off.inSource);
    CHECK(off.reason.find("turned off") != std::string::npos);
    CHECK(off.file == project / ".retromanager" / "RomIndex" / "source-1.json");
    RomIndexLocation changed;
    changed.SetMayWriteIntoSource(false);
    CHECK_FALSE(changed.ForFolderSource(source, project, "x").inSource);

    // A disk image: always beside the project.
    const auto image = location.ForImageSource(project, "image-1");
    CHECK_FALSE(image.inSource);
    CHECK(image.file == project / ".retromanager" / "RomIndex" / "image-1.json");
    CHECK(image.reason == "disk image");

    // A source id is made safe as a file name.
    CHECK(RomIndexLocation::ProjectIndexFile(project, "a/b:c*d").filename() == "a_b_c_d.json");
    CHECK(RomIndexLocation::ProjectIndexFile(project, "").filename() == "Source.json");
    CHECK(RomIndexLocation::ProjectIndexFile(project, "..").filename() == "Source.json");
    // Saving beside the project creates its folders.
    REQUIRE(index.Save(beside.file).has_value());
    CHECK(std::filesystem::exists(beside.file));
}
