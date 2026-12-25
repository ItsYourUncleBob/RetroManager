#pragma once

#include <chrono>
#include <memory>
#include <string>
#include <vector>

#include "Curation/BulkPlan.h"
#include "Curation/BulkResult.h"
#include "GDCommandStack.h"
#include "GDDocument.h"
#include "GDTransaction.h"

namespace RetroManager
{

// The apply phase of a bulk command: carries out a plan on the main thread through the document's commands (GDSetPropertyCommand per changed
// game, GDReorderChildrenCommand per reordered system), inside ONE transaction of the command stack: one undo step. A game or system that
// is gone is skipped with a note; nothing throws. Works in slices (see ListFilterApplier): the transaction stays open between slices, so
// nothing else may use the command stack until Commit or Abort. Destroying the applier before Commit undoes what was applied.
class BulkApplier
{
public:
    static constexpr std::size_t MaxNotes = 50;

    BulkApplier(GenericData::GDDocument& document, GenericData::GDCommandStack& stack, BulkPlan plan);
    ~BulkApplier();
    BulkApplier(const BulkApplier&) = delete;
    BulkApplier& operator=(const BulkApplier&) = delete;

    // Applies until the budget is used up or the plan is done; at least one step per call. True when everything is applied.
    bool ApplySlice(std::chrono::milliseconds budget);
    void ApplyAll() { ApplySlice(std::chrono::hours(24)); }
    bool IsDone() const { return m_nextChange >= m_plan.changes.size() && m_nextReorder >= m_plan.reorders.size(); }
    // Work done and in all (BulkPlan::Work).
    std::size_t Done() const { return m_done; }
    std::size_t Total() const { return m_total; }

    // Closes the transaction as one undo step (none when nothing changed).
    void Commit();
    // Undoes what was applied and closes the transaction.
    void Abort();
    bool IsOpen() const { return m_transaction != nullptr && m_transaction->IsOpen(); }

    // The result so far (final after the last slice).
    BulkResult Result() const;

private:
    void ApplyChange(const BulkChange& change);
    void ApplyReorder(const BulkReorder& reorder);
    void Skip(std::string note);

    GenericData::GDDocument& m_document;
    GenericData::GDCommandStack& m_stack;
    BulkPlan m_plan;
    std::unique_ptr<GenericData::GDTransaction> m_transaction;
    std::size_t m_nextChange = 0;
    std::size_t m_nextReorder = 0;
    std::size_t m_done = 0;
    std::size_t m_total = 0;
    std::size_t m_changed = 0;
    std::size_t m_reordered = 0;
    std::size_t m_skipped = 0;
    std::vector<std::string> m_notes;
    std::chrono::steady_clock::time_point m_started;
};

} // namespace RetroManager
