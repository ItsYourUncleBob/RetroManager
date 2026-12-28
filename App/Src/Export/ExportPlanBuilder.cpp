#include "Export/ExportPlanBuilder.h"

#include <chrono>
#include <format>
#include <set>
#include <system_error>

#include "Bios/BiosPlanner.h"
#include "Export/ExportFolderView.h"
#include "Export/ExportGatherer.h"
#include "Export/ExportManifest.h"
#include "Export/ExportPathRules.h"
#include "Export/ExportPlanner.h"
#include "Import/ImportSourceSet.h"

namespace RetroManager
{

using GenericData::Error;

std::expected<ExportRunPlan, Error> ExportPlanBuilder::Build(const ExportSnapshot& snapshot, const std::vector<ExportWantedFile>& extra, const std::atomic<bool>* cancel)
{
    const auto start = std::chrono::steady_clock::now();
    std::error_code ec;
    if (!std::filesystem::is_directory(snapshot.destination.root, ec))
    {
        return std::unexpected(Error(std::format("the destination folder '{}' does not exist (is the device or share connected?)", snapshot.destination.root.generic_string())));
    }
    std::expected<ExportManifest, Error> manifest = ExportManifest::Load(snapshot.destination.root);
    if (!manifest)
        return std::unexpected(manifest.error().WithContext("the destination's manifest cannot be used, so nothing is exported"));

    const ImportSourceSet sources(snapshot.sources);
    ExportWanted wanted = ExportGatherer::Gather(snapshot, sources, cancel);
    for (const ExportProblem& problem : snapshot.problems)
        wanted.problems.push_back(problem);
    if (cancel != nullptr && cancel->load())
        return std::unexpected(Error("the export was cancelled while the sources were read"));
    if (snapshot.destination.exportBios && (snapshot.mode == ExportMode::Everything || snapshot.mode == ExportMode::ChangesOnly))
    {
        BiosPlan bios = BiosPlanner::Plan(snapshot, sources, cancel);
        if (cancel != nullptr && cancel->load())
            return std::unexpected(Error("the export was cancelled while the BIOS files were looked for"));
        wanted.sourceFailure = wanted.sourceFailure || bios.sourceFailure;
        for (ExportProblem& problem : bios.problems)
            wanted.problems.push_back(std::move(problem));
        wanted.biosCounts = std::move(bios.consoleCounts);
        for (ExportWantedFile& file : bios.files)
            wanted.extra.push_back(std::move(file));
    }
    for (const ExportWantedFile& file : extra)
        wanted.extra.push_back(file);

    ExportFolderView view(snapshot.destination.root);
    std::vector<ExportProblem> viewProblems;
    if (snapshot.mode == ExportMode::Everything || snapshot.mode == ExportMode::MetadataOnly)
    {
        std::set<std::string> folders;
        for (const ExportSystemSnapshot& system : snapshot.systems)
            folders.insert(system.folderName);
        for (const auto& [path, file] : manifest->Files())
        {
            const std::optional<std::string> rest = ExportPathRules::RelativeTo(path, "roms");
            const std::size_t slash = rest ? rest->find('/') : std::string::npos;
            if (slash != std::string::npos)
                folders.insert(rest->substr(0, slash));
        }
        if (const std::expected<void, Error> listed = view.Preload(std::vector<std::string>(folders.begin(), folders.end()), cancel); !listed)
        {
            if (cancel != nullptr && cancel->load())
                return std::unexpected(Error("the export was cancelled while the destination was read"));
            ExportProblem problem;
            problem.kind = ExportProblemKind::Note;
            problem.message = listed.error().ToString() + "; its files are looked at one by one instead";
            viewProblems.push_back(std::move(problem));
        }
    }
    ExportRunPlan plan = ExportPlanner::Plan(snapshot, wanted, *manifest, view);
    for (ExportProblem& problem : viewProblems)
        plan.problems.push_back(std::move(problem));
    plan.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    return plan;
}

} // namespace RetroManager
