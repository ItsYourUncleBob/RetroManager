#pragma once

#include "GDCommandStack.h"
#include "GDDocument.h"
#include "Identify/IdentifyTypes.h"
#include "Systems/RetroSystemTable.h"

namespace RetroManager
{

// Identify Games as one synchronous call (tests, tools): runs an IdentifyRunner on a pool of its own and waits for it, draining the main
// thread queue itself. Call from the main thread.
class IdentifyService
{
public:
    IdentifyService() = delete;

    [[nodiscard]] static IdentifyResult Run(GenericData::GDDocument& document, GenericData::GDCommandStack& stack, const IdentifyRequest& request, const RetroSystemTable& table);
};

} // namespace RetroManager
