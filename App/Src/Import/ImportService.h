#pragma once

#include <atomic>
#include <expected>
#include <string>
#include <vector>

#include "Error.h"
#include "GDCommandStack.h"
#include "GDDocument.h"
#include "Import/ImportPlan.h"
#include "Import/ImportRequest.h"
#include "Import/ImportResult.h"
#include "Import/ImportSnapshot.h"
#include "Import/ImportSourceSet.h"
#include "Systems/RetroSystemTable.h"

namespace RetroManager
{

// The five import commands as a synchronous service: snapshot, read, plan, apply, in that order on the calling thread (the main
// thread). The tests and the asynchronous ImportRunner use the same pieces. Apply is one transaction on the command stack: one undo
// step named after the command, or none when nothing changes (a second identical import).
class ImportService
{
public:
    ImportService() = delete;

    // The whole command. An Error only when it cannot start (no project content, an unknown system); problems with a source are in the
    // result.
    [[nodiscard]] static std::expected<ImportResult, GenericData::Error> Run(GenericData::GDDocument& document, GenericData::GDCommandStack& stack,
                                                                             const ImportRequest& request, const RetroSystemTable& table);

    // Reads and plans from a snapshot (worker-safe: no model access). Plans a second time when games may have moved to another extension.
    [[nodiscard]] static ImportPlan ReadAndPlan(const ImportSnapshot& snapshot, const ImportSourceSet& sources, const std::atomic<bool>* cancel, double* readSeconds = nullptr,
                                                double* planSeconds = nullptr);

    // The RetroSystem ids of the snapshot's systems, by index (for the applier).
    [[nodiscard]] static std::vector<GenericData::UniqueId> SystemIds(const ImportSnapshot& snapshot);

    // The text of the undo entry.
    [[nodiscard]] static std::string UndoText(const ImportSnapshot& snapshot);

    // The second half of ReadAndPlan, shared with the runner: plans, asks for the moved ROMs, plans again.
    [[nodiscard]] static ImportPlan PlanWithRelinks(const ImportSnapshot& snapshot, const ImportReadData& data, const ImportSourceSet& sources, const std::atomic<bool>* cancel);
};

} // namespace RetroManager
