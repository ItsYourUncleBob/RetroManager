#include "Curation/ListFilterApplier.h"

#include <format>

#include "Data/Games/RetroGame.h"
#include "GDSetPropertyCommand.h"

namespace RetroManager
{

using namespace GenericData;

ListFilterApplier::ListFilterApplier(GDDocument& document, GDCommandStack& stack, ListFilterPlan plan, std::string text)
    : m_document(document), m_stack(stack), m_plan(std::move(plan))
{
    m_transaction = std::make_unique<GDTransaction>(m_stack, std::move(text));
}

ListFilterApplier::~ListFilterApplier() = default;

void ListFilterApplier::Skip(std::string note)
{
    ++m_skipped;
    if (m_notes.size() < MaxNotes)
        m_notes.push_back(std::move(note));
}

bool ListFilterApplier::ApplySlice(std::chrono::milliseconds budget)
{
    if (!IsOpen())
        return IsDone();
    const auto deadline = std::chrono::steady_clock::now() + budget;
    do
    {
        if (IsDone())
            break;
        Apply(m_plan.changes[m_next]);
        ++m_next;
    } while (std::chrono::steady_clock::now() < deadline);
    return IsDone();
}

void ListFilterApplier::Apply(const ListFilterChange& change)
{
    auto* game = dynamic_cast<RetroGame*>(m_document.Find(change.gameId));
    if (game == nullptr)
    {
        Skip("a game is no longer in the project");
        return;
    }
    bool changed = false;
    if (game->IsIncluded() != change.include)
    {
        std::expected<std::unique_ptr<GDSetPropertyCommand>, Error> set = GDSetPropertyCommand::Create(*game, "IsIncluded", Value::From(change.include));
        if (set)
        {
            m_transaction->Execute(std::move(*set));
            changed = true;
        }
        else
            Skip(std::format("game '{}': IsIncluded: {}", game->Name(), set.error().ToString()));
    }
    if (game->OurRanking() != change.ranking)
    {
        std::expected<std::unique_ptr<GDSetPropertyCommand>, Error> set = GDSetPropertyCommand::Create(*game, "OurRanking", Value::From(change.ranking));
        if (set)
        {
            m_transaction->Execute(std::move(*set));
            changed = true;
        }
        else
            Skip(std::format("game '{}': OurRanking: {}", game->Name(), set.error().ToString()));
    }
    if (changed)
        ++m_changed;
}

void ListFilterApplier::Commit()
{
    if (IsOpen())
        m_transaction->Commit();
}

void ListFilterApplier::Abort()
{
    // A transaction that is destroyed without Commit undoes what it ran.
    m_transaction.reset();
}

} // namespace RetroManager
