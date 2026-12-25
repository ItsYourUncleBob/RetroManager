#pragma once

#include "Curation/ListFilterTypes.h"
#include "GDCommandStack.h"
#include "GDDocument.h"
#include "Systems/RetroSystemTable.h"

namespace RetroManager
{

// Filter By List File as one synchronous call (tests, tools): runs a ListFilterRunner on a pool of its own and waits for it, draining the main
// thread queue itself. Call from the main thread.
class ListFilterService
{
public:
    ListFilterService() = delete;

    // `useLaunchBox` false matches by title only (the default of the tests).
    [[nodiscard]] static ListFilterResult Run(GenericData::GDDocument& document, GenericData::GDCommandStack& stack, const ListFilterRequest& request,
                                              const RetroSystemTable& table, bool useLaunchBox = true);
};

} // namespace RetroManager
