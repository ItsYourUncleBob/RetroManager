#include "Imaging/MixGenerateRun.h"

#include <algorithm>
#include <map>
#include <mutex>
#include <set>
#include <thread>

#include "GDPngEncoder.h"
#include "Imaging/MixCompositor.h"
#include "Imaging/MixIndex.h"
#include "Imaging/MixOutputs.h"

namespace RetroManager
{

namespace
{

// What happened to one item.
struct Outcome
{
    enum class Kind
    {
        NotLooked,
        Generated,
        UpToDate,
        Removed,
        CannotBuild,
        Failed
    };
    Kind kind = Kind::NotLooked;
    std::string text;
    // The picture is gone (removed, or removed after a failed composition): the index entry goes.
    bool eraseTag = false;
};

MixGenerateEntry EntryOf(const MixGenerateItem& item, std::string text)
{
    return MixGenerateEntry{item.output.systemId, item.output.gameName, item.output.outputTag, item.output.file, std::move(text)};
}

bool RemoveFile(const std::filesystem::path& file, std::string& problem)
{
    std::error_code error;
    std::filesystem::remove(file, error);
    if (error)
    {
        problem = error.message();
        return false;
    }
    return true;
}

Outcome Process(const MixGenerateItem& item)
{
    Outcome outcome;
    switch (item.action)
    {
    case MixGenerateAction::UpToDate:
        outcome.kind = Outcome::Kind::UpToDate;
        return outcome;
    case MixGenerateAction::CannotBuild:
        outcome.kind = Outcome::Kind::CannotBuild;
        outcome.text = item.reason;
        return outcome;
    case MixGenerateAction::Remove:
    {
        std::string problem;
        if (!RemoveFile(item.output.file, problem))
        {
            outcome.kind = Outcome::Kind::Failed;
            outcome.text = "the old picture cannot be removed (" + problem + "); " + item.reason;
            return outcome;
        }
        outcome.kind = Outcome::Kind::Removed;
        outcome.eraseTag = true;
        outcome.text = "removed the old picture: " + item.reason;
        return outcome;
    }
    case MixGenerateAction::Generate:
        break;
    }

    auto composed = MixCompositor::Compose(item.plan);
    if (!composed)
    {
        outcome.kind = Outcome::Kind::Failed;
        outcome.text = std::string(composed.error().Message());
        // A picture that cannot be made now is not current: the old one goes, so that it is not exported.
        if (item.fileExists)
        {
            std::string problem;
            if (RemoveFile(item.output.file, problem))
            {
                outcome.eraseTag = true;
                outcome.text += " (the old picture was removed)";
            }
        }
        return outcome;
    }
    std::error_code error;
    std::filesystem::create_directories(item.output.file.parent_path(), error);
    if (error)
    {
        outcome.kind = Outcome::Kind::Failed;
        outcome.text = "cannot create the folder " + item.output.file.parent_path().generic_string() + ": " + error.message();
        return outcome;
    }
    if (auto written = GenericData::GDPngEncoder::EncodeToFile(*composed->image, item.output.file); !written)
    {
        outcome.kind = Outcome::Kind::Failed;
        outcome.text = std::string(written.error().Message());
        return outcome;
    }
    outcome.kind = Outcome::Kind::Generated;
    outcome.text = "generated (" + item.reason + ")";
    return outcome;
}

// What the worker threads share.
struct Shared
{
    const MixGenerateSnapshot& snapshot;
    const std::atomic<bool>& cancel;
    MixGenerateProgress* progress;
    std::vector<Outcome> outcomes;
    std::atomic<std::size_t> next;
};

// A worker thread: takes the next item until none is left or the run is cancelled. Each item has its own slot in `outcomes`.
void Work(Shared& shared)
{
    const std::size_t count = shared.snapshot.items.size();
    for (;;)
    {
        if (shared.cancel.load())
            return;
        const std::size_t i = shared.next.fetch_add(1);
        if (i >= count)
            return;
        shared.outcomes[i] = Process(shared.snapshot.items[i]);
        if (shared.progress != nullptr)
        {
            ++shared.progress->done;
            if (shared.outcomes[i].kind == Outcome::Kind::Generated)
                ++shared.progress->generated;
            if (shared.outcomes[i].kind == Outcome::Kind::Failed)
                ++shared.progress->failed;
        }
    }
}

} // namespace

MixGenerateReport MixGenerateRun::Run(const MixGenerateSnapshot& snapshot, const std::atomic<bool>& cancel, MixGenerateProgress* progress, int workers)
{
    MixGenerateReport report;
    report.notes = snapshot.notes;
    const std::size_t count = snapshot.items.size();
    if (progress != nullptr)
    {
        progress->total = count;
        progress->done = 0;
        progress->generated = 0;
        progress->failed = 0;
    }

    Shared shared{snapshot, cancel, progress, std::vector<Outcome>(snapshot.items.size()), {0}};
    std::size_t threads = workers > 0 ? static_cast<std::size_t>(workers) : std::max<std::size_t>(1, std::thread::hardware_concurrency() > 1 ? std::thread::hardware_concurrency() - 1 : 1);
    threads = std::min(threads, std::max<std::size_t>(count, 1));
    if (threads <= 1)
        Work(shared);
    else
    {
        std::vector<std::thread> pool;
        for (std::size_t t = 0; t < threads; ++t)
            pool.emplace_back(&Work, std::ref(shared));
        for (std::thread& thread : pool)
            thread.join();
    }
    const std::vector<Outcome>& outcomes = shared.outcomes;

    // The report, and the tags to write.
    std::map<std::string, std::map<std::string, std::pair<bool, std::string>>> changes; // system -> key -> (erase, tag)
    for (std::size_t i = 0; i < count; ++i)
    {
        const MixGenerateItem& item = snapshot.items[i];
        const Outcome& outcome = outcomes[i];
        switch (outcome.kind)
        {
        case Outcome::Kind::NotLooked:
            ++report.notProcessed;
            break;
        case Outcome::Kind::UpToDate:
            ++report.upToDate;
            break;
        case Outcome::Kind::Generated:
            report.generated.push_back(EntryOf(item, outcome.text));
            changes[item.output.systemId][item.output.key] = {false, item.tag};
            break;
        case Outcome::Kind::Removed:
            report.removed.push_back(EntryOf(item, outcome.text));
            changes[item.output.systemId][item.output.key] = {true, {}};
            break;
        case Outcome::Kind::CannotBuild:
            report.cannotBuild.push_back(EntryOf(item, outcome.text));
            break;
        case Outcome::Kind::Failed:
            report.failed.push_back(EntryOf(item, outcome.text));
            if (outcome.eraseTag)
                changes[item.output.systemId][item.output.key] = {true, {}};
            break;
        }
    }
    report.cancelled = cancel.load() && report.notProcessed > 0;

    for (auto& [systemId, keys] : changes)
    {
        const std::filesystem::path file = MixOutputs::IndexFile(snapshot.projectFolder, systemId);
        std::string problem;
        MixIndex index = MixIndex::Load(file, &problem);
        for (const auto& [key, change] : keys)
        {
            if (change.first)
                index.Erase(key);
            else
                index.Set(key, change.second);
        }
        if (!index.Changed())
            continue;
        if (auto saved = index.Save(file); !saved)
            report.notes.push_back(systemId + ": the index of the generated pictures could not be written (" + std::string(saved.error().Message()) +
                                   "): those pictures count as stale");
    }
    return report;
}

} // namespace RetroManager
