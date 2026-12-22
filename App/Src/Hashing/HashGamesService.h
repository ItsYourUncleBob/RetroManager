#pragma once

#include "GDCommandStack.h"
#include "GDDocument.h"
#include "Hashing/HashGamesTypes.h"
#include "Systems/RetroSystemTable.h"

namespace RetroManager
{

// Hash Games as one synchronous call (tests, tools): runs a HashGamesRunner on a pool of its own and waits for it, draining the main
// thread queue itself. Call from the main thread.
class HashGamesService
{
public:
    HashGamesService() = delete;
    [[nodiscard]] static HashGamesResult Run(GenericData::GDDocument& document, GenericData::GDCommandStack& stack, const HashGamesRequest& request, const RetroSystemTable& table);
};

} // namespace RetroManager
