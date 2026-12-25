#include "Curation/BulkApplier.h"

#include <format>

#include "Curation/BulkCommandNames.h"
#include "Curation/ReorderChildrenCommand.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "GDSetPropertyCommand.h"

namespace RetroManager
{

using namespace GenericData;

namespace
{

std::string_view PropertyName(BulkProperty property)
{
    switch (property)
    {
    case BulkProperty::IsIncluded:
        return "IsIncluded";
    case BulkProperty::MakeFavorite:
        return "MakeFavorite";
    case BulkProperty::MakeKidGame:
        return "MakeKidGame";
    }
    return {};
}

} // namespace

BulkApplier::BulkApplier(GDDocument& document, GDCommandStack& stack, BulkPlan plan)
    : m_document(document), m_stack(stack), m_plan(std::move(plan)), m_total(m_plan.Work()), m_started(std::chrono::steady_clock::now())
{
    m_transaction = std::make_unique<GDTransaction>(m_stack, std::string(BulkCommandNames::Label(m_plan.kind)));
}

BulkApplier::~BulkApplier() = default;

void BulkApplier::Skip(std::string note)
{
    ++m_skipped;
    if (m_notes.size() < MaxNotes)
        m_notes.push_back(std::move(note));
}

bool BulkApplier::ApplySlice(std::chrono::milliseconds budget)
{
    if (!IsOpen())
        return IsDone();
    const auto deadline = std::chrono::steady_clock::now() + budget;
    do
    {
        if (IsDone())
            break;
        if (m_nextChange < m_plan.changes.size())
        {
            ApplyChange(m_plan.changes[m_nextChange]);
            ++m_nextChange;
            ++m_done;
        }
        else
        {
            const BulkReorder& reorder = m_plan.reorders[m_nextReorder];
            ApplyReorder(reorder);
            ++m_nextReorder;
            m_done += reorder.order.size();
        }
    } while (std::chrono::steady_clock::now() < deadline);
    return IsDone();
}

void BulkApplier::ApplyChange(const BulkChange& change)
{
    auto* game = dynamic_cast<RetroGame*>(m_document.Find(change.game));
    if (game == nullptr)
    {
        Skip("a game is no longer in the project");
        return;
    }
    std::expected<std::unique_ptr<GDSetPropertyCommand>, Error> set = GDSetPropertyCommand::Create(*game, PropertyName(change.property), Value::From(change.value));
    if (!set)
    {
        Skip(std::format("game '{}': {}: {}", game->Name(), PropertyName(change.property), set.error().ToString()));
        return;
    }
    m_transaction->Execute(std::move(*set));
    ++m_changed;
}

void BulkApplier::ApplyReorder(const BulkReorder& reorder)
{
    auto* system = dynamic_cast<RetroSystem*>(m_document.Find(reorder.system));
    if (system == nullptr)
    {
        Skip("a system is no longer in the project");
        return;
    }
    std::vector<GDItem*> order;
    order.reserve(reorder.order.size());
    for (const UniqueId& id : reorder.order)
        order.push_back(dynamic_cast<GDItem*>(m_document.Find(id)));
    std::expected<std::unique_ptr<ReorderChildrenCommand>, Error> command =
        ReorderChildrenCommand::Create(*system, std::move(order), std::string(BulkCommandNames::Label(m_plan.kind)));
    if (!command)
    {
        Skip(std::format("system '{}': the games changed since the plan: {}", system->Name(), command.error().ToString()));
        return;
    }
    m_transaction->Execute(std::move(*command));
    ++m_reordered;
}

void BulkApplier::Commit()
{
    if (IsOpen())
        m_transaction->Commit();
}

void BulkApplier::Abort()
{
    // A transaction that is destroyed without Commit undoes what it ran.
    m_transaction.reset();
}

BulkResult BulkApplier::Result() const
{
    BulkResult result;
    result.kind = m_plan.kind;
    result.systemsLooked = m_plan.systemsLooked;
    result.gamesLooked = m_plan.gamesLooked;
    result.gamesChanged = m_changed;
    result.systemsReordered = m_reordered;
    result.skipped = m_skipped;
    result.notes = m_notes;
    result.lines = m_plan.lines;
    result.applySeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - m_started).count();
    return result;
}

} // namespace RetroManager
