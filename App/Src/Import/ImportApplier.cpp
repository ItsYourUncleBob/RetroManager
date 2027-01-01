#include "Import/ImportApplier.h"

#include <format>

#include "Data/Games/RetroFilesSource.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "GDAddChildCommand.h"
#include "GDRegistry.h"
#include "GDRenameCommand.h"
#include "GDSetPropertyCommand.h"

namespace RetroManager
{

using namespace GenericData;

ImportApplier::ImportApplier(GDDocument& document, GDCommandStack& stack, ImportPlan plan, std::vector<UniqueId> systemIds, std::string text)
    : m_document(document), m_stack(stack), m_plan(std::move(plan)), m_systemIds(std::move(systemIds))
{
    m_total = m_plan.creates.size() + m_plan.updates.size() + m_plan.excludes.size();
    m_transaction = std::make_unique<GDTransaction>(m_stack, std::move(text));
}

ImportApplier::~ImportApplier() = default;

void ImportApplier::Skip(std::string note)
{
    ++m_result.skipped;
    if (m_result.notes.size() < ImportApplyResult::MaxNotes)
        m_result.notes.push_back(std::move(note));
}

void ImportApplier::Sanitize(ImportGameValues& values) const
{
    FixSource(values.sourceForRom);
    for (UniqueId& id : values.sourceForMedia)
        FixSource(id);
}

void ImportApplier::FixSource(UniqueId& id) const
{
    if (!id.IsNull() && dynamic_cast<RetroFilesSource*>(m_document.Find(id)) == nullptr)
        id = UniqueId();
}

bool ImportApplier::ApplySlice(std::chrono::milliseconds budget)
{
    if (!IsOpen())
        return IsDone();
    const auto deadline = std::chrono::steady_clock::now() + budget;
    const std::size_t creates = m_plan.creates.size();
    const std::size_t updates = m_plan.updates.size();
    do
    {
        if (m_next >= m_total)
            break;
        if (m_next < creates)
            ApplyCreate(m_plan.creates[m_next]);
        else if (m_next < creates + updates)
            ApplyUpdate(m_plan.updates[m_next - creates]);
        else
            ApplyExclude(m_plan.excludes[m_next - creates - updates]);
        ++m_next;
    } while (std::chrono::steady_clock::now() < deadline);
    return IsDone();
}

void ImportApplier::ApplyCreate(const ImportGameCreate& item)
{
    auto* system = item.systemIndex < m_systemIds.size() ? dynamic_cast<RetroSystem*>(m_document.Find(m_systemIds[item.systemIndex])) : nullptr;
    if (system == nullptr)
    {
        Skip(std::format("game '{}' not added: its system is no longer in the project", item.values.name));
        return;
    }
    std::unique_ptr<RetroGame> game = GDRegistry::Instance().Create<RetroGame>(CreateMode::New);
    ImportGameValues values = item.values;
    Sanitize(values);
    values.ApplyTo(*game);
    game->SetIsIncluded(item.isIncluded);
    std::expected<std::unique_ptr<GDAddChildCommand>, Error> command = GDAddChildCommand::Create(*system, std::move(game));
    if (!command)
    {
        Skip(std::format("game '{}' not added: {}", item.values.name, command.error().ToString()));
        return;
    }
    m_transaction->Execute(std::move(*command));
    ++m_result.created;
    if (!item.isIncluded)
        ++m_result.createdNotIncluded;
}

void ImportApplier::ApplyUpdate(const ImportGameUpdate& item)
{
    auto* game = dynamic_cast<RetroGame*>(m_document.Find(item.gameId));
    if (game == nullptr)
    {
        Skip(std::format("game '{}' not updated: it is no longer in the project", item.oldValues.name));
        return;
    }
    if (!m_scratchOld)
    {
        m_scratchOld = GDRegistry::Instance().Create<RetroGame>(CreateMode::New);
        m_scratchNew = GDRegistry::Instance().Create<RetroGame>(CreateMode::New);
    }
    ImportGameValues oldValues = item.oldValues;
    ImportGameValues newValues = item.newValues;
    Sanitize(oldValues);
    Sanitize(newValues);
    oldValues.ApplyTo(*m_scratchOld);
    newValues.ApplyTo(*m_scratchNew);
    std::size_t changed = 0;
    for (const ImportPropertyChange& change : item.changes)
    {
        if (change.property == "Name")
        {
            if (game->Name() != m_scratchOld->Name())
            {
                Skip(std::format("game '{}': Name was changed after the import read the project; left as it is", game->Name()));
                continue;
            }
            std::expected<std::unique_ptr<GDRenameCommand>, Error> rename = GDRenameCommand::Create(*game, m_scratchNew->Name());
            if (!rename)
            {
                Skip(std::format("game '{}' not renamed: {}", game->Name(), rename.error().ToString()));
                continue;
            }
            m_transaction->Execute(std::move(*rename));
            ++changed;
            continue;
        }
        std::expected<Value, Error> live = game->GetProperty(change.property);
        std::expected<Value, Error> before = m_scratchOld->GetProperty(change.property);
        std::expected<Value, Error> after = m_scratchNew->GetProperty(change.property);
        if (!live || !before || !after)
        {
            Skip(std::format("game '{}': property {} is not known", game->Name(), change.property));
            continue;
        }
        if (!(*live == *before))
        {
            Skip(std::format("game '{}': {} was changed after the import read the project; left as it is", game->Name(), change.property));
            continue;
        }
        std::expected<std::unique_ptr<GDSetPropertyCommand>, Error> set = GDSetPropertyCommand::Create(*game, change.property, std::move(*after));
        if (!set)
        {
            Skip(std::format("game '{}': {}: {}", game->Name(), change.property, set.error().ToString()));
            continue;
        }
        m_transaction->Execute(std::move(*set));
        ++changed;
    }
    if (changed != 0)
    {
        ++m_result.updated;
        m_result.propertiesChanged += changed;
    }
}

void ImportApplier::ApplyExclude(const ImportGameExclude& item)
{
    auto* game = dynamic_cast<RetroGame*>(m_document.Find(item.gameId));
    if (game == nullptr)
    {
        Skip(std::format("game '{}' not excluded: it is no longer in the project", item.gameName));
        return;
    }
    if (!game->IsIncluded())
        return;
    std::expected<std::unique_ptr<GDSetPropertyCommand>, Error> set = GDSetPropertyCommand::Create(*game, "IsIncluded", Value::From(false));
    if (!set)
    {
        Skip(std::format("game '{}' not excluded: {}", item.gameName, set.error().ToString()));
        return;
    }
    m_transaction->Execute(std::move(*set));
    ++m_result.excluded;
}

void ImportApplier::Commit()
{
    if (IsOpen())
        m_transaction->Commit();
}

void ImportApplier::Abort()
{
    // A transaction that is destroyed without Commit undoes what it ran.
    m_transaction.reset();
}

} // namespace RetroManager
