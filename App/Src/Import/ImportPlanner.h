#pragma once

#include <vector>

#include "Import/ImportPlan.h"
#include "Import/ImportReadData.h"
#include "Import/ImportSnapshot.h"

namespace RetroManager
{

// The planning phase: a pure function from the snapshot of the project and what the sources held to the plan. No I/O, no model, no
// threads: it is the part of the import with the rules, and the part the tests go through rule by rule (Docs/Design/Import.md).
class ImportPlanner
{
public:
    ImportPlanner() = delete;

    // `relinks[system index]` are the answers of ImportReader::FindRelinks to the queries of an earlier plan; null on the first call. A plan
    // made without answers has `relinkQueries` when Import Data has included games that no source lists: ask, then plan again.
    [[nodiscard]] static ImportPlan Plan(const ImportSnapshot& snapshot, const ImportReadData& data,
                                         const std::vector<std::vector<ImportRelinkAnswer>>* relinks = nullptr);

    // The properties that differ between two values, in the order of the property panel.
    [[nodiscard]] static std::vector<ImportPropertyChange> Diff(const ImportGameValues& before, const ImportGameValues& after,
                                                                const std::vector<ImportSourceInfo>& sources);

    // The key of the name match: white space collapsed and trimmed, ASCII letters lower-cased.
    [[nodiscard]] static std::string NameKey(std::string_view name);
    // False for empty text and for a hash of only zeros (a placeholder that many unrelated games share).
    [[nodiscard]] static bool IsUsableHash(std::string_view hash);
};

} // namespace RetroManager
