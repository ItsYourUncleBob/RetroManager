#pragma once

#include <chrono>
#include <memory>
#include <string>
#include <vector>

#include "Curation/ListFilterPlan.h"
#include "GDCommandStack.h"
#include "GDDocument.h"
#include "GDTransaction.h"

namespace RetroManager
{

// The apply phase of Filter By List File: carries out a plan on the main thread, through the document's property commands, inside ONE
// transaction of the command stack: one undo step, which restores IsIncluded and OurRanking of every game. A game that is gone is skipped
// with a note; nothing throws. Works in slices like IdentifyApplier: the transaction stays open between slices, so nothing else may use the
// command stack until Commit or Abort. Destroying the applier before Commit undoes what was applied.
class ListFilterApplier
{
public:
    static constexpr std::size_t MaxNotes = 50;

    ListFilterApplier(GenericData::GDDocument& document, GenericData::GDCommandStack& stack, ListFilterPlan plan, std::string text);
    ~ListFilterApplier();
    ListFilterApplier(const ListFilterApplier&) = delete;
    ListFilterApplier& operator=(const ListFilterApplier&) = delete;

    // Applies changes until the budget is used up or the plan is done; at least one per call. True when everything is applied.
    bool ApplySlice(std::chrono::milliseconds budget);
    void ApplyAll() { ApplySlice(std::chrono::hours(24)); }
    bool IsDone() const { return m_next >= m_plan.changes.size(); }
    std::size_t Done() const { return m_next; }
    std::size_t Total() const { return m_plan.changes.size(); }

    // Closes the transaction as one undo step (none when nothing changed).
    void Commit();
    // Undoes what was applied and closes the transaction.
    void Abort();
    bool IsOpen() const { return m_transaction != nullptr && m_transaction->IsOpen(); }

    std::size_t GamesChanged() const { return m_changed; }
    std::size_t Skipped() const { return m_skipped; }
    const std::vector<std::string>& Notes() const { return m_notes; }

private:
    void Apply(const ListFilterChange& change);
    void Skip(std::string note);

    GenericData::GDDocument& m_document;
    GenericData::GDCommandStack& m_stack;
    ListFilterPlan m_plan;
    std::unique_ptr<GenericData::GDTransaction> m_transaction;
    std::size_t m_next = 0;
    std::size_t m_changed = 0;
    std::size_t m_skipped = 0;
    std::vector<std::string> m_notes;
};

} // namespace RetroManager
