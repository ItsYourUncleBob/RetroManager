#pragma once

#include "Curation/BulkPlan.h"
#include "Curation/BulkRequest.h"
#include "Curation/BulkResult.h"
#include "GDCommandStack.h"
#include "GDDocument.h"

namespace RetroManager
{

// A bulk command as one synchronous call on the main thread: plan, apply all, commit (one undo step, none when nothing changes). For the
// quick cases (the user interface runs the big ones as a job, BulkRunner) and for tests and tools.
class BulkService
{
public:
    BulkService() = delete;

    [[nodiscard]] static BulkResult Run(GenericData::GDDocument& document, GenericData::GDCommandStack& stack, const BulkRequest& request);
    // The same for a plan made earlier.
    [[nodiscard]] static BulkResult Apply(GenericData::GDDocument& document, GenericData::GDCommandStack& stack, BulkPlan plan);
};

} // namespace RetroManager
