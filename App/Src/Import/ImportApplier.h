#pragma once

#include <chrono>
#include <memory>
#include <string>
#include <vector>

#include "GDCommandStack.h"
#include "GDDocument.h"
#include "GDTransaction.h"
#include "Import/ImportApplyResult.h"
#include "Import/ImportPlan.h"
#include "Import/ImportSnapshot.h"

namespace RetroManager
{

class RetroGame;

// The apply phase: carries out a plan on the main thread, through the document's commands, inside ONE transaction of the command stack
// (one undo step, named after the command). The plan is checked against the live project as each item is applied: a system or game
// that is gone is skipped with a note, and so is a property the user changed since the snapshot; nothing throws.
//
// The work can be done in slices (ApplySlice with a time budget) so that the application keeps drawing; the transaction stays open
// between slices, so nothing else may use the command stack until Commit or Abort (the library treats that as a programmer error).
// Abort, and destroying the applier before Commit, undo what was applied and leave the stack as it was.
class ImportApplier
{
public:
    // `systemIds[i]` is the RetroSystem item of system index i of the plan (ImportSnapshot::systems). `text` is the undo entry's text. The plan is moved in.
    ImportApplier(GenericData::GDDocument& document, GenericData::GDCommandStack& stack, ImportPlan plan, std::vector<GenericData::UniqueId> systemIds, std::string text);
    ~ImportApplier();
    ImportApplier(const ImportApplier&) = delete;
    ImportApplier& operator=(const ImportApplier&) = delete;

    // Applies items until the budget is used up or the plan is done; at least one item per call. Returns true when everything is applied.
    bool ApplySlice(std::chrono::milliseconds budget);
    // Applies everything.
    void ApplyAll() { ApplySlice(std::chrono::hours(24)); }
    bool IsDone() const { return m_next >= m_total; }
    std::size_t Done() const { return m_next; }
    std::size_t Total() const { return m_total; }

    // Closes the transaction as one undo step (none when nothing changed). After this nothing more can be applied.
    void Commit();
    // Undoes what was applied and closes the transaction.
    void Abort();
    bool IsOpen() const { return m_transaction != nullptr && m_transaction->IsOpen(); }

    const ImportApplyResult& Result() const { return m_result; }
    const ImportPlan& Plan() const { return m_plan; }

private:
    void ApplyCreate(const ImportGameCreate& item);
    void ApplyUpdate(const ImportGameUpdate& item);
    void ApplyExclude(const ImportGameExclude& item);
    void Skip(std::string note);
    // The ids of sources that are not in the project any more become the null id.
    void Sanitize(ImportGameValues& values) const;
    void FixSource(GenericData::UniqueId& id) const;

    GenericData::GDDocument& m_document;
    GenericData::GDCommandStack& m_stack;
    ImportPlan m_plan;
    std::vector<GenericData::UniqueId> m_systemIds;
    std::unique_ptr<GenericData::GDTransaction> m_transaction;
    std::size_t m_next = 0;
    std::size_t m_total = 0;
    ImportApplyResult m_result;
    std::unique_ptr<RetroGame> m_scratchOld;
    std::unique_ptr<RetroGame> m_scratchNew;
};

} // namespace RetroManager
