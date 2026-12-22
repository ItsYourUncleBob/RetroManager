// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <format>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "BlockHasher.h"
#include "GDMainThreadQueue.h"
#include "GDWorkerPool.h"
#include "Hashing/RomHashBatch.h"
#include "Hashing/RomHashRequests.h"
#include "Hashing/RomIndexLocation.h"
#include "Import/RomScanner.h"
#include "Support/TestBatchWatcher.h"
#include "Support/TestBytes.h"
#include "Support/TestCountingSource.h"
#include "Support/TestMainThread.h"
#include "Support/TestTreeSources.h"
#include "Support/TestZipWriter.h"

using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

GenericData::HashResult Reference(const std::vector<std::byte>& bytes)
{
    GenericData::BlockHasher hasher;
    hasher.Update(bytes);
    return hasher.Result();
}

RetroSystemInfo System(const std::string& id, bool arcade = false)
{
    RetroSystemInfo system;
    system.id = id;
    system.isArcade = arcade;
    system.extensions = {".sfc", ".zip", ".bin"};
    return system;
}

// A tree of `count` made-up ROMs; every fifth is a zip with one entry. `expected` gets the hashes of what should be hashed, by key.
TestShareTree MakeRoms(int count, std::size_t baseSize, std::map<std::string, GenericData::HashResult>& expected)
{
    TestShareTree tree;
    for (int i = 0; i < count; ++i)
    {
        const std::vector<std::byte> bytes = TestBytes::Pattern(baseSize + static_cast<std::size_t>(i % 13) * 1000, static_cast<std::uint32_t>(i + 1));
        if (i % 5 == 4)
        {
            tree.AddFile(std::format("/roms/snes/Zipped {:04}.zip", i), TestZipWriter::SingleEntry(std::format("Inner {}.sfc", i), bytes, i % 2 == 0));
            expected[std::format("snes/Zipped {:04}.zip", i)] = Reference(bytes);
        }
        else
        {
            tree.AddFile(std::format("/roms/snes/Game {:04}.sfc", i), bytes);
            expected[std::format("snes/Game {:04}.sfc", i)] = Reference(bytes);
        }
    }
    return tree;
}

std::vector<RomHashRequest> Requests(const FileSource& source, const RetroSystemInfo& system)
{
    const auto scan = RomScanner::Scan(source, system);
    REQUIRE(scan.has_value());
    return RomHashRequests::FromScan(*scan, system);
}

void CheckOutcomes(const RomHashBatch& batch, const std::map<std::string, GenericData::HashResult>& expected)
{
    REQUIRE(batch.Outcomes().size() == expected.size());
    for (const RomHashOutcome& outcome : batch.Outcomes())
    {
        INFO(outcome.request.key);
        REQUIRE((outcome.status == RomHashOutcome::Status::Hashed || outcome.status == RomHashOutcome::Status::FromIndex));
        const GenericData::HashResult& want = expected.at(outcome.request.key);
        CHECK(outcome.result.hashes.crc32 == want.crc32);
        CHECK(outcome.result.hashes.md5 == want.md5);
        CHECK(outcome.result.hashes.sha1 == want.sha1);
        CHECK(outcome.result.hashes.size == want.size);
    }
}

} // namespace

TEST_CASE("a batch hashes every ROM on the pool and reports progress")
{
    std::map<std::string, GenericData::HashResult> expected;
    TestTreeSources sources("BatchBasic", MakeRoms(60, 5000, expected));
    for (const bool image : {false, true})
    {
        INFO(std::string(image ? "disk image" : "folder"));
        const auto source = image ? sources.OpenImage() : sources.OpenFolder();
        GenericData::GDMainThreadQueue queue;
        GenericData::GDWorkerPool pool(queue, 4);
        RomHashBatch batch(pool, source, Requests(*source, System("snes")));
        TestBatchWatcher watcher(batch);
        CHECK_FALSE(batch.IsStarted());
        batch.Start();
        REQUIRE(TestMainThread::DrainUntil(queue, &watcher.finished));

        CHECK(batch.IsFinished());
        CHECK(watcher.finishedCount == 1);
        CHECK(watcher.keys.size() == expected.size());
        CheckOutcomes(batch, expected);
        for (const RomHashOutcome& outcome : batch.Outcomes())
        {
            CHECK(outcome.status == RomHashOutcome::Status::Hashed);
            CHECK(outcome.result.fileSize == outcome.request.size);
        }
        const RomHashProgress progress = batch.Progress();
        CHECK(progress.finished);
        CHECK_FALSE(progress.cancelled);
        CHECK(progress.filesDone == progress.filesTotal);
        CHECK(progress.filesTotal == expected.size());
        CHECK(progress.bytesDone == progress.bytesTotal);
        CHECK(progress.bytesTotal > 300000);
        // Zips were hashed by their entries.
        std::size_t zips = 0;
        for (const RomHashOutcome& outcome : batch.Outcomes())
            zips += outcome.result.hashed == RomHashedPart::ZipEntry ? 1 : 0;
        CHECK(zips == 12);
    }
}

TEST_CASE("results are the same with one thread and with many, and on every run")
{
    std::map<std::string, GenericData::HashResult> expected;
    TestTreeSources sources("BatchRepeat", MakeRoms(80, 3000, expected), false);
    const auto source = sources.OpenFolder();
    for (const std::size_t threads : {1u, 2u, 8u})
    {
        for (int run = 0; run < 3; ++run)
        {
            INFO(threads << " threads, run " << run);
            GenericData::GDMainThreadQueue queue;
            GenericData::GDWorkerPool pool(queue, threads);
            RomHashBatch batch(pool, source, Requests(*source, System("snes")));
            TestBatchWatcher watcher(batch);
            batch.Start();
            REQUIRE(TestMainThread::DrainUntil(queue, &watcher.finished));
            CheckOutcomes(batch, expected);
            CHECK(watcher.keys.size() == 80);
        }
    }
}

TEST_CASE("a batch of many small files finishes with every outcome delivered once")
{
    std::map<std::string, GenericData::HashResult> expected;
    TestTreeSources sources("BatchMany", MakeRoms(600, 100, expected), false);
    const auto source = sources.OpenFolder();
    GenericData::GDMainThreadQueue queue;
    GenericData::GDWorkerPool pool(queue, 4);
    RomHashBatch batch(pool, source, Requests(*source, System("snes")));
    TestBatchWatcher watcher(batch);
    batch.Start();
    REQUIRE(TestMainThread::DrainUntil(queue, &watcher.finished));
    CheckOutcomes(batch, expected);
    std::map<std::string, int> seen;
    for (const std::string& key : watcher.keys)
        ++seen[key];
    CHECK(seen.size() == 600);
    for (const auto& item : seen)
        CHECK(item.second == 1);
    CHECK(queue.ExceptionCount() == 0);
}

TEST_CASE("cancelling mid-way delivers every outcome, some cancelled, and finishes")
{
    std::map<std::string, GenericData::HashResult> expected;
    TestTreeSources sources("BatchCancel", MakeRoms(200, 200000, expected), false);
    const auto source = sources.OpenFolder();
    GenericData::GDMainThreadQueue queue;
    GenericData::GDWorkerPool pool(queue, 2);
    RomHashBatch batch(pool, source, Requests(*source, System("snes")));
    TestBatchWatcher watcher(batch, 5);
    batch.Start();
    REQUIRE(TestMainThread::DrainUntil(queue, &watcher.finished));

    CHECK(watcher.finishedCount == 1);
    CHECK(batch.Progress().cancelled);
    CHECK(batch.Progress().filesDone == 200);
    std::size_t hashed = 0;
    std::size_t cancelled = 0;
    for (const RomHashOutcome& outcome : batch.Outcomes())
    {
        CHECK(outcome.status != RomHashOutcome::Status::Pending);
        if (outcome.status == RomHashOutcome::Status::Hashed)
        {
            ++hashed;
            // What was hashed before the cancel is right.
            CHECK(outcome.result.hashes.sha1 == expected.at(outcome.request.key).sha1);
        }
        else
            CHECK(outcome.status == RomHashOutcome::Status::Cancelled);
        cancelled += outcome.status == RomHashOutcome::Status::Cancelled ? 1 : 0;
    }
    CHECK(hashed >= 5);
    CHECK(cancelled > 0);
    CHECK(hashed + cancelled == 200);
}

TEST_CASE("a batch that is destroyed early leaves nothing behind")
{
    std::map<std::string, GenericData::HashResult> expected;
    TestTreeSources sources("BatchDestroy", MakeRoms(100, 100000, expected), false);
    const auto source = sources.OpenFolder();
    GenericData::GDMainThreadQueue queue;
    GenericData::GDWorkerPool pool(queue, 2);
    {
        RomHashBatch batch(pool, source, Requests(*source, System("snes")));
        batch.Start();
    }
    pool.Shutdown();
    queue.Drain();
    CHECK(queue.ExceptionCount() == 0);
}

TEST_CASE("a batch with nothing to do, an arcade system and a missing file")
{
    std::map<std::string, GenericData::HashResult> expected;
    TestTreeSources sources("BatchEdge", MakeRoms(6, 1000, expected), false);
    const auto source = sources.OpenFolder();
    GenericData::GDMainThreadQueue queue;
    GenericData::GDWorkerPool pool(queue, 2);

    {
        RomHashBatch batch(pool, source, {});
        TestBatchWatcher watcher(batch);
        batch.Start();
        CHECK(watcher.finishedCount == 1);
        CHECK(batch.IsFinished());
        CHECK(batch.Progress().filesTotal == 0);
    }

    // Arcade: no requests at all.
    const auto scan = RomScanner::Scan(*source, System("snes", true));
    REQUIRE(scan.has_value());
    CHECK(scan->roms.size() == 6);
    CHECK(RomHashRequests::FromScan(*scan, System("snes", true)).empty());

    // A file that disappeared after the scan fails alone.
    std::vector<RomHashRequest> requests = Requests(*source, System("snes"));
    RomHashRequest missing;
    missing.key = "snes/Gone.sfc";
    missing.sharePath = "/roms/snes/Gone.sfc";
    missing.size = 10;
    requests.push_back(missing);
    RomHashBatch batch(pool, source, requests);
    TestBatchWatcher watcher(batch);
    batch.Start();
    REQUIRE(TestMainThread::DrainUntil(queue, &watcher.finished));
    std::size_t failed = 0;
    for (const RomHashOutcome& outcome : batch.Outcomes())
    {
        if (outcome.status == RomHashOutcome::Status::Failed)
        {
            ++failed;
            CHECK(outcome.request.key == "snes/Gone.sfc");
            CHECK_FALSE(outcome.error.empty());
        }
        else
            CHECK(outcome.status == RomHashOutcome::Status::Hashed);
    }
    CHECK(failed == 1);
}

TEST_CASE("the batch consults the index first and hashes only the misses")
{
    std::map<std::string, GenericData::HashResult> expected;
    TestTreeSources sources("BatchIndex", MakeRoms(40, 2000, expected), false);
    const auto folder = sources.OpenFolder();
    const auto counting = std::make_shared<TestCountingSource>(folder);
    const std::filesystem::path indexFile = RomIndexLocation::ProjectIndexFile(sources.WorkFolder(), "source-1");

    GenericData::GDMainThreadQueue queue;
    GenericData::GDWorkerPool pool(queue, 3);
    RomIndex index;
    RomHashBatch::Options options;
    options.index = &index;
    options.indexFile = indexFile;

    // Cold: everything is hashed, and the index is saved when the batch ends.
    {
        RomHashBatch batch(pool, counting, Requests(*folder, System("snes")), options);
        TestBatchWatcher watcher(batch);
        batch.Start();
        REQUIRE(TestMainThread::DrainUntil(queue, &watcher.finished));
        CheckOutcomes(batch, expected);
        CHECK(counting->OpenCount() == 40);
        CHECK(batch.IndexSaveError().empty());
    }
    CHECK(index.Size() == 40);
    CHECK(std::filesystem::exists(indexFile));

    // Warm, with the index loaded again from its file: nothing is opened.
    std::string warning;
    RomIndex loaded = RomIndex::LoadOrEmpty(indexFile, warning);
    CHECK(warning.empty());
    CHECK(loaded.Size() == 40);
    options.index = &loaded;
    {
        RomHashBatch batch(pool, counting, Requests(*folder, System("snes")), options);
        TestBatchWatcher watcher(batch);
        batch.Start();
        REQUIRE(TestMainThread::DrainUntil(queue, &watcher.finished));
        CheckOutcomes(batch, expected);
        CHECK(counting->OpenCount() == 40);
        for (const RomHashOutcome& outcome : batch.Outcomes())
            CHECK(outcome.status == RomHashOutcome::Status::FromIndex);
        CHECK(batch.Progress().bytesDone == batch.Progress().bytesTotal);
        // The zips keep what they were hashed from.
        CHECK(loaded.Lookup("snes/Zipped 0004.zip", folder->Stat("/roms/snes/Zipped 0004.zip")->size, folder->Stat("/roms/snes/Zipped 0004.zip")->modifiedTime)->hash.hashed == RomHashedPart::ZipEntry);
    }

    // One file changes size: only it is hashed again.
    {
        std::ofstream out(sources.FolderRoot() / "roms" / "snes" / "Game 0001.sfc", std::ios::binary | std::ios::trunc);
        const std::vector<std::byte> changed = TestBytes::Pattern(777, 99);
        out.write(reinterpret_cast<const char*>(changed.data()), static_cast<std::streamsize>(changed.size()));
        out.close();
        expected["snes/Game 0001.sfc"] = Reference(changed);
    }
    {
        const int before = counting->OpenCount();
        RomHashBatch batch(pool, counting, Requests(*folder, System("snes")), options);
        TestBatchWatcher watcher(batch);
        batch.Start();
        REQUIRE(TestMainThread::DrainUntil(queue, &watcher.finished));
        CheckOutcomes(batch, expected);
        CHECK(counting->OpenCount() == before + 1);
        std::size_t hashed = 0;
        for (const RomHashOutcome& outcome : batch.Outcomes())
            hashed += outcome.status == RomHashOutcome::Status::Hashed ? 1 : 0;
        CHECK(hashed == 1);
    }
}
