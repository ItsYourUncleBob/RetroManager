#include "Import/ImportService.h"

#include <chrono>

#include "Import/ImportApplier.h"
#include "Import/ImportPlanner.h"
#include "Import/ImportReader.h"
#include "Import/ImportSnapshotBuilder.h"

namespace RetroManager
{

namespace
{

double SecondsSince(std::chrono::steady_clock::time_point start)
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

} // namespace

std::vector<GenericData::UniqueId> ImportService::SystemIds(const ImportSnapshot& snapshot)
{
    std::vector<GenericData::UniqueId> ids;
    ids.reserve(snapshot.systems.size());
    for (const ImportSystemSnapshot& system : snapshot.systems)
        ids.push_back(system.id);
    return ids;
}

std::string ImportService::UndoText(const ImportSnapshot& snapshot)
{
    return std::string(ImportCommandName(snapshot.kind));
}

ImportPlan ImportService::PlanWithRelinks(const ImportSnapshot& snapshot, const ImportReadData& data, const ImportSourceSet& sources, const std::atomic<bool>* cancel)
{
    ImportPlan plan = ImportPlanner::Plan(snapshot, data);
    if (!plan.NeedsRelinkAnswers())
        return plan;
    std::vector<std::vector<ImportRelinkAnswer>> answers(snapshot.systems.size());
    for (std::size_t s = 0; s < snapshot.systems.size(); ++s)
    {
        if (!plan.relinkQueries[s].empty())
            answers[s] = ImportReader::FindRelinks(snapshot, sources, s, plan.relinkQueries[s], cancel);
    }
    return ImportPlanner::Plan(snapshot, data, &answers);
}

ImportPlan ImportService::ReadAndPlan(const ImportSnapshot& snapshot, const ImportSourceSet& sources, const std::atomic<bool>* cancel, double* readSeconds, double* planSeconds)
{
    const auto readStart = std::chrono::steady_clock::now();
    ImportReadData data = ImportReader::ReadAll(snapshot, sources, cancel);
    if (readSeconds != nullptr)
        *readSeconds = SecondsSince(readStart);
    const auto planStart = std::chrono::steady_clock::now();
    ImportPlan plan = PlanWithRelinks(snapshot, data, sources, cancel);
    if (planSeconds != nullptr)
        *planSeconds = SecondsSince(planStart);
    return plan;
}

std::expected<ImportResult, GenericData::Error> ImportService::Run(GenericData::GDDocument& document, GenericData::GDCommandStack& stack, const ImportRequest& request,
                                                                   const RetroSystemTable& table)
{
    std::expected<ImportSnapshot, GenericData::Error> snapshot = ImportSnapshotBuilder::Build(document, request, table);
    if (!snapshot)
        return std::unexpected(snapshot.error());
    ImportSourceSet sources(snapshot->sources);
    ImportResult result;
    result.kind = request.kind;
    ImportPlan plan = ReadAndPlan(*snapshot, sources, nullptr, &result.readSeconds, &result.planSeconds);
    result.TakePlan(plan);
    const auto applyStart = std::chrono::steady_clock::now();
    ImportApplier applier(document, stack, std::move(plan), SystemIds(*snapshot), UndoText(*snapshot));
    applier.ApplyAll();
    applier.Commit();
    result.applied = applier.Result();
    result.applySeconds = SecondsSince(applyStart);
    return result;
}

} // namespace RetroManager
