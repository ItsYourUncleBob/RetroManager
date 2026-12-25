#pragma once

#include <chrono>
#include <memory>
#include <string>
#include <vector>

#include "GDCommandStack.h"
#include "GDDocument.h"
#include "GDTransaction.h"
#include "Identify/IdentifyPlan.h"

namespace RetroManager
{

class RetroGame;

// The apply phase of Identify Games: carries out a plan on the main thread, through the document's commands (property commands, and the
// rename command for a name), inside ONE transaction of the command stack: one undo step. A game that is gone, or whose name is not the
// one the plan saw, is skipped with a note; nothing throws.
//
// Like ImportApplier it works in slices (ApplySlice with a time budget) so that the application keeps drawing, and the transaction stays
// open between slices, so nothing else may use the command stack until Commit or Abort. Destroying the applier before Commit undoes
// what was applied.
class IdentifyApplier
{
public:
    static constexpr std::size_t MaxNotes = 50;

    IdentifyApplier(GenericData::GDDocument& document, GenericData::GDCommandStack& stack, IdentifyPlan plan, std::string text);
    ~IdentifyApplier();
    IdentifyApplier(const IdentifyApplier&) = delete;
    IdentifyApplier& operator=(const IdentifyApplier&) = delete;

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
    void Apply(const IdentifyChange& change);
    // True when the property was set (it differed).
    bool SetText(RetroGame& game, const char* property, const std::string& value);
    void Skip(std::string note);

    GenericData::GDDocument& m_document;
    GenericData::GDCommandStack& m_stack;
    IdentifyPlan m_plan;
    std::unique_ptr<GenericData::GDTransaction> m_transaction;
    std::unique_ptr<RetroGame> m_scratch;
    std::size_t m_next = 0;
    std::size_t m_changed = 0;
    std::size_t m_skipped = 0;
    std::vector<std::string> m_notes;
};

} // namespace RetroManager
