#include "Curation/BulkService.h"

#include "Curation/BulkApplier.h"
#include "Curation/BulkPlanner.h"

namespace RetroManager
{

BulkResult BulkService::Run(GenericData::GDDocument& document, GenericData::GDCommandStack& stack, const BulkRequest& request)
{
    return Apply(document, stack, BulkPlanner::Plan(document, request));
}

BulkResult BulkService::Apply(GenericData::GDDocument& document, GenericData::GDCommandStack& stack, BulkPlan plan)
{
    if (plan.IsEmpty())
    {
        BulkResult result;
        result.kind = plan.kind;
        result.systemsLooked = plan.systemsLooked;
        result.gamesLooked = plan.gamesLooked;
        result.lines = std::move(plan.lines);
        return result;
    }
    BulkApplier applier(document, stack, std::move(plan));
    applier.ApplyAll();
    applier.Commit();
    return applier.Result();
}

} // namespace RetroManager
