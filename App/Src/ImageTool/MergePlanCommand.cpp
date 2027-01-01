#include "ImageTool/MergePlanCommand.h"

#include <algorithm>
#include <chrono>
#include <format>
#include <iterator>
#include <ostream>
#include <system_error>

#include "ImageTool/ImageToolLines.h"
#include "ImageTool/ImageToolProgress.h"
#include "ImageTool/MergePlanFile.h"
#include "ImageTool/MergeSystemPlanner.h"
#include "ImageTool/MergeTargets.h"
#include "Import/RomScanner.h"
#include "Path.h"
#include "Sources/ShareFolder.h"
#include "Systems/EmbeddedSystemTable.h"

namespace RetroManager
{

using GenericData::Error;

namespace
{

namespace fs = std::filesystem;

int Usage(ImageToolContext& context, std::string_view path, std::string_view message)
{
    ImageToolLines::WriteFailure(context.out, path, message);
    context.err << "RetroImageTool: " << path << ": " << message << '\n';
    return 2;
}

void WriteNote(ImageToolContext& context, std::string_view system, std::string_view key, std::string_view text)
{
    JsonLine line;
    line.Add("system", system).Add(key, text);
    line.Write(context.out);
}

} // namespace

int MergePlanCommand::Run(const ImageToolOptions& options, ImageToolContext& context, const DiskImage& image)
{
    const auto start = std::chrono::steady_clock::now();
    const fs::path collectionRoot = GenericData::Path::FromUtf8(options.collection);
    const fs::path planFile = GenericData::Path::FromUtf8(options.plan);
    std::error_code code;

    // Everything that can be refused is refused before the long work.
    if (!fs::is_directory(collectionRoot / "roms", code))
        return Usage(context, options.collection, "is not a collection folder (it has no folder 'roms')");
    if (fs::exists(fs::symlink_status(planFile, code)))
        return Usage(context, options.plan, "is there already; a plan is never written over");
    if (MergeTargets::IsInside(planFile, collectionRoot / "roms"))
        return Usage(context, options.plan, "the plan may not lie inside the collection's 'roms'");
    if (!fs::is_directory(fs::absolute(planFile, code).parent_path(), code))
        return Usage(context, options.plan, "the folder for the plan is not there");
    const fs::path lists = GenericData::Path::FromUtf8(options.lists);
    if (!options.lists.empty() && !fs::is_directory(lists, code))
        return Usage(context, options.lists, "is not a folder of official lists");

    const std::expected<RetroSystemTable, Error> table = EmbeddedSystemTable::Load();
    if (!table)
        return Usage(context, "Systems.json", table.error().ToString());
    for (const std::string& id : options.systems)
    {
        if (table->Find(id) == nullptr)
            return Usage(context, id, "is not a system id");
    }
    const std::expected<std::unique_ptr<ShareFolder>, Error> collection = ShareFolder::Open(collectionRoot);
    if (!collection)
        return Usage(context, options.collection, collection.error().ToString());
    const std::expected<std::vector<FileEntry>, Error> folders = image.ListDirectory("/roms");
    if (!folders)
    {
        ImageToolLines::WriteFailure(context.out, "/roms", folders.error().ToString());
        return 1;
    }
    for (const std::string& id : options.systems)
    {
        if (!std::ranges::any_of(*folders, [&id](const FileEntry& entry) { return entry.name == id; }))
            WriteNote(context, id, "warning", "the image has no folder for this system");
    }

    ImageToolProgress progress(context, 0, 0);
    std::vector<MergePlanRow> rows;
    std::array<std::size_t, 5> totals{};
    std::uint64_t addBytes = 0;
    std::uint64_t failures = 0;
    std::uint64_t leftOut = 0;
    bool cancelled = false;
    for (const FileEntry& folder : *folders)
    {
        if (context.Cancelled())
        {
            cancelled = true;
            break;
        }
        if (folder.kind != FileKind::Directory || folder.name.starts_with('.'))
            continue;
        if (!options.systems.empty() && std::ranges::find(options.systems, folder.name) == options.systems.end())
            continue;
        const RetroSystemInfo* system = table->Find(folder.name);
        std::string_view reason;
        if (system == nullptr)
            reason = "not a system of the system table";
        else if (folder.isSymlink)
            reason = "a link to a folder is not followed";
        else if (system->isArcade || system->id == "daphne")
            reason = "arcade systems and daphne are not merged";
        if (!reason.empty())
        {
            WriteNote(context, folder.name, "leftOut", reason);
            ++leftOut;
            continue;
        }
        if (!(*collection)->IsDirectory((*collection)->SystemDirectory(system->id)))
        {
            const std::expected<RomScanResult, Error> scan = RomScanner::Scan(image, *system, {}, {}, context.cancel);
            JsonLine line;
            line.Add("system", folder.name).Add("leftOut", "the collection does not have this system");
            if (scan)
                line.Add("games", static_cast<std::uint64_t>(scan->roms.size()));
            line.Write(context.out);
            ++leftOut;
            continue;
        }

        MergeOfficialList official;
        if (!options.lists.empty())
        {
            for (const std::string& problem : official.Load(lists / GenericData::Path::FromUtf8(system->id)))
                WriteNote(context, system->id, "warning", problem);
        }
        std::expected<MergeSystemResult, Error> result = MergeSystemPlanner::Plan(image, **collection, *system, official, context, progress);
        if (!result)
        {
            if (context.Cancelled())
            {
                cancelled = true;
                break;
            }
            WriteNote(context, system->id, "error", result.error().ToString());
            ++failures;
            continue;
        }
        if (result->cancelled)
        {
            cancelled = true;
            break;
        }
        for (const std::string& warning : result->warnings)
            WriteNote(context, system->id, "warning", warning);
        JsonLine line;
        line.Add("system", system->id)
            .Add("add", static_cast<std::uint64_t>(result->counts[0]))
            .Add("present", static_cast<std::uint64_t>(result->counts[1]))
            .Add("possibleDuplicate", static_cast<std::uint64_t>(result->counts[2]))
            .Add("notAGame", static_cast<std::uint64_t>(result->counts[3]))
            .Add("review", static_cast<std::uint64_t>(result->counts[4]))
            .Add("addBytes", result->addBytes)
            .Add("listedButMissing", static_cast<std::uint64_t>(result->listedMissing));
        line.Write(context.out);
        for (std::size_t i = 0; i < totals.size(); ++i)
            totals[i] += result->counts[i];
        addBytes += result->addBytes;
        failures += result->failures;
        std::ranges::move(result->rows, std::back_inserter(rows));
    }

    // A cancelled run writes no plan: half of one would look like a whole one.
    if (!cancelled)
    {
        if (const std::expected<void, Error> written = MergePlanFile::Write(planFile, rows); !written)
        {
            ImageToolLines::WriteFailure(context.out, options.plan, written.error().ToString());
            ++failures;
        }
    }
    JsonLine counts;
    counts.Add("command", "merge-plan")
        .Add("rows", static_cast<std::uint64_t>(rows.size()))
        .Add("add", static_cast<std::uint64_t>(totals[0]))
        .Add("present", static_cast<std::uint64_t>(totals[1]))
        .Add("possibleDuplicate", static_cast<std::uint64_t>(totals[2]))
        .Add("notAGame", static_cast<std::uint64_t>(totals[3]))
        .Add("review", static_cast<std::uint64_t>(totals[4]))
        .Add("addBytes", addBytes)
        .Add("leftOut", leftOut)
        .Add("failures", failures)
        .AddBool("cancelled", cancelled)
        .AddSeconds("elapsedSeconds", std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
    ImageToolLines::WriteSummary(context.out, counts);
    return failures != 0 || cancelled ? 1 : 0;
}

} // namespace RetroManager
