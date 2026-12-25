#include "Identify/IdentifyApplier.h"

#include <format>

#include "Data/Games/RetroGame.h"
#include "GDRegistry.h"
#include "GDRenameCommand.h"
#include "GDSetPropertyCommand.h"

namespace RetroManager
{

using namespace GenericData;

IdentifyApplier::IdentifyApplier(GDDocument& document, GDCommandStack& stack, IdentifyPlan plan, std::string text)
    : m_document(document), m_stack(stack), m_plan(std::move(plan))
{
    m_transaction = std::make_unique<GDTransaction>(m_stack, std::move(text));
}

IdentifyApplier::~IdentifyApplier() = default;

void IdentifyApplier::Skip(std::string note)
{
    ++m_skipped;
    if (m_notes.size() < MaxNotes)
        m_notes.push_back(std::move(note));
}

bool IdentifyApplier::ApplySlice(std::chrono::milliseconds budget)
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

bool IdentifyApplier::SetText(RetroGame& game, const char* property, const std::string& value)
{
    const std::expected<Value, Error> live = game.GetProperty(property);
    if (live && *live == Value::From(value))
        return false;
    std::expected<std::unique_ptr<GDSetPropertyCommand>, Error> set = GDSetPropertyCommand::Create(game, property, Value::From(value));
    if (!set)
    {
        Skip(std::format("game '{}': {}: {}", game.Name(), property, set.error().ToString()));
        return false;
    }
    m_transaction->Execute(std::move(*set));
    return true;
}

void IdentifyApplier::Apply(const IdentifyChange& change)
{
    auto* game = dynamic_cast<RetroGame*>(m_document.Find(change.gameId));
    if (game == nullptr)
    {
        Skip("a game is no longer in the project");
        return;
    }
    bool changed = SetText(*game, "IdentifiedName", change.identifiedName);
    changed = SetText(*game, "IdentifiedBy", change.identifiedBy) || changed;
    if (game->DumpStatus() != change.status)
    {
        if (!m_scratch)
            m_scratch = GDRegistry::Instance().Create<RetroGame>(CreateMode::New);
        m_scratch->SetDumpStatus(change.status);
        std::expected<Value, Error> value = m_scratch->GetProperty("DumpStatus");
        std::expected<std::unique_ptr<GDSetPropertyCommand>, Error> set =
            value ? GDSetPropertyCommand::Create(*game, "DumpStatus", std::move(*value)) : std::unexpected(value.error());
        if (set)
        {
            m_transaction->Execute(std::move(*set));
            changed = true;
        }
        else
            Skip(std::format("game '{}': DumpStatus: {}", game->Name(), set.error().ToString()));
    }
    if (change.rename)
    {
        if (game->Name() != change.oldName)
            Skip(std::format("game '{}': Name was changed after identification read the project; left as it is", game->Name()));
        else
        {
            std::expected<std::unique_ptr<GDRenameCommand>, Error> rename = GDRenameCommand::Create(*game, change.newName);
            if (!rename)
                Skip(std::format("game '{}' not renamed: {}", game->Name(), rename.error().ToString()));
            else
            {
                m_transaction->Execute(std::move(*rename));
                changed = true;
                // The name now comes from a DAT file: an import must not put the file name back.
                if (!m_scratch)
                    m_scratch = GDRegistry::Instance().Create<RetroGame>(CreateMode::New);
                auto& origins = m_scratch->MetadataOriginsMutable();
                origins.assign(game->MetadataOrigins().begin(), game->MetadataOrigins().end());
                bool found = false;
                for (auto& [field, origin] : origins)
                {
                    if (field == "Name")
                    {
                        origin = MetadataOrigin::Identified;
                        found = true;
                    }
                }
                if (!found)
                    origins.emplace_back("Name", MetadataOrigin::Identified);
                std::expected<Value, Error> value = m_scratch->GetProperty("MetadataOrigins");
                std::expected<std::unique_ptr<GDSetPropertyCommand>, Error> set =
                    value ? GDSetPropertyCommand::Create(*game, "MetadataOrigins", std::move(*value)) : std::unexpected(value.error());
                if (set)
                    m_transaction->Execute(std::move(*set));
                else
                    Skip(std::format("game '{}': MetadataOrigins: {}", game->Name(), set.error().ToString()));
            }
        }
    }
    if (changed)
        ++m_changed;
}

void IdentifyApplier::Commit()
{
    if (IsOpen())
        m_transaction->Commit();
}

void IdentifyApplier::Abort()
{
    // A transaction that is destroyed without Commit undoes what it ran.
    m_transaction.reset();
}

} // namespace RetroManager
