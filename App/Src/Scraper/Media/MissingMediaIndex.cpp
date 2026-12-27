#include "Scraper/Media/MissingMediaIndex.h"

#include "DDProperty.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Mix/MixData.h"
#include "Data/RetroProject.h"
#include "Data/Scraper/ScraperConfig.h"
#include "Data/Scraper/ScraperGame.h"
#include "Data/Scraper/ScraperGameMedia.h"
#include "Data/Scraper/ScraperSystem.h"
#include "Data/Scraper/ScraperSystemMedia.h"

namespace RetroManager
{

using namespace GenericData;

namespace
{

// Under the scraper configuration or a mix: a change there can change which slots a system has.
bool InConfiguration(const GDObject& object)
{
    for (const GDObject* item = &object; item != nullptr; item = item->Owner())
        if (dynamic_cast<const ScraperConfig*>(item) != nullptr || dynamic_cast<const MixData*>(item) != nullptr)
            return true;
    return false;
}

} // namespace

MissingMediaIndex::MissingMediaIndex(GDDocument& document, GDCommandStack* stack) : m_document(document), m_resolver(document, &m_files)
{
    m_propertyConnection = document.PropertyChanged.Connect(this, &MissingMediaIndex::OnPropertyChanged);
    m_addedConnection = document.ObjectAdded.Connect(this, &MissingMediaIndex::OnObjectAdded);
    m_removingConnection = document.ObjectRemoving.Connect(this, &MissingMediaIndex::OnObjectRemoving);
    if (stack != nullptr)
    {
        m_hasStack = true;
        m_stackConnection = stack->Changed.Connect(this, &MissingMediaIndex::OnStackChanged);
    }
}

MissingMediaIndex::~MissingMediaIndex() = default;

void MissingMediaIndex::Prepare()
{
    if (m_resolverStale)
    {
        m_resolver.Refresh();
        m_resolverStale = false;
    }
}

MissingMediaIndex::Value MissingMediaIndex::RawGame(const RetroGame& game)
{
    if (const auto found = m_games.find(game.Id()); found != m_games.end())
        return found->second;
    Prepare();
    const std::optional<MediaPriority> worst = m_resolver.MissingPriority(game);
    const Value value = worst ? static_cast<Value>(*worst) : static_cast<Value>(-1);
    m_games[game.Id()] = value;
    ++m_stats.gamesComputed;
    return value;
}

std::optional<MediaPriority> MissingMediaIndex::Game(const RetroGame& game)
{
    if (!game.IsEffectivelyIncluded())
        return std::nullopt;
    const Value value = RawGame(game);
    return value < 0 ? std::nullopt : std::optional<MediaPriority>(static_cast<MediaPriority>(value));
}

std::optional<MediaPriority> MissingMediaIndex::System(const RetroSystem& system)
{
    Value value = -1;
    if (const auto found = m_systems.find(system.Id()); found != m_systems.end())
        value = found->second;
    else
    {
        if (system.IsEffectivelyIncluded())
            for (const auto& child : system.Children())
                if (const auto* game = dynamic_cast<const RetroGame*>(child.get()); game != nullptr && game->IsEffectivelyIncluded())
                    value = std::max(value, RawGame(*game));
        m_systems[system.Id()] = value;
        ++m_stats.systemsComputed;
    }
    return value < 0 ? std::nullopt : std::optional<MediaPriority>(static_cast<MediaPriority>(value));
}

void MissingMediaIndex::Invalidate(const RetroGame& game)
{
    m_games.erase(game.Id());
    if (const auto* system = dynamic_cast<const RetroSystem*>(game.Owner()))
        m_systems.erase(system->Id());
    MarkDirty();
}

void MissingMediaIndex::ForgetSystemGames(const RetroSystem& system)
{
    for (const auto& child : system.Children())
        if (dynamic_cast<const RetroGame*>(child.get()) != nullptr)
            m_games.erase(child->Id());
    m_systems.erase(system.Id());
}

void MissingMediaIndex::Invalidate(const RetroSystem& system)
{
    ForgetSystemGames(system);
    m_resolverStale = true;
    MarkDirty();
}

void MissingMediaIndex::ForgetAll()
{
    m_games.clear();
    m_systems.clear();
    m_resolverStale = true;
    MarkDirty();
}

void MissingMediaIndex::Rebuild()
{
    m_files.Clear();
    ForgetAll();
}

MissingMediaIndex::Stats MissingMediaIndex::GetStats() const
{
    Stats stats = m_stats;
    stats.filesAsked = m_files.Asked();
    return stats;
}

void MissingMediaIndex::NotifyIfChanged()
{
    if (!m_dirty)
        return;
    m_dirty = false;
    Changed.Emit();
}

void MissingMediaIndex::Note(GDObject& object, bool structural, const DDProperty* property)
{
    if (dynamic_cast<RetroProject*>(&object) != nullptr)
    {
        if (property != nullptr && property->Name() == "ScrapeCacheRoot")
            Rebuild();
        return;
    }
    if (auto* game = dynamic_cast<RetroGame*>(&object))
    {
        if (structural || (property != nullptr && property->Name() == "IsIncluded"))
            Invalidate(*game);
        return;
    }
    if (auto* system = dynamic_cast<RetroSystem*>(&object))
    {
        if (structural || (property != nullptr && (property->Name() == "IsIncluded" || property->Name() == "System")))
            Invalidate(*system);
        return;
    }
    if (auto* media = dynamic_cast<ScraperGameMedia*>(&object))
    {
        if (const auto* owner = dynamic_cast<const ScraperGame*>(media->Owner()))
            if (const auto* game = dynamic_cast<const RetroGame*>(m_document.Find(owner->GameRef().id)))
                Invalidate(*game);
        return;
    }
    if (auto* scrapedGame = dynamic_cast<ScraperGame*>(&object))
    {
        m_resolverStale = true;
        if (const auto* game = dynamic_cast<const RetroGame*>(m_document.Find(scrapedGame->GameRef().id)))
            Invalidate(*game);
        MarkDirty();
        return;
    }
    if (auto* scrapedSystem = dynamic_cast<ScraperSystem*>(&object))
    {
        m_resolverStale = true;
        if (const auto* system = dynamic_cast<const RetroSystem*>(m_document.Find(scrapedSystem->SystemRef().id)))
            Invalidate(*system);
        MarkDirty();
        return;
    }
    if (auto* systemMedia = dynamic_cast<ScraperSystemMedia*>(&object))
    {
        if (const auto* owner = dynamic_cast<const ScraperSystem*>(systemMedia->Owner()))
            if (const auto* system = dynamic_cast<const RetroSystem*>(m_document.Find(owner->SystemRef().id)))
                Invalidate(*system);
        return;
    }
    if (InConfiguration(object))
        ForgetAll();
}

void MissingMediaIndex::OnPropertyChanged(GDObject& object, const DDProperty& property)
{
    Note(object, false, &property);
    if (!m_hasStack)
        NotifyIfChanged();
}

void MissingMediaIndex::OnObjectAdded(GDObject& object)
{
    Note(object, true, nullptr);
    if (!m_hasStack)
        NotifyIfChanged();
}

void MissingMediaIndex::OnObjectRemoving(GDObject& object)
{
    // The object is still in the tree: only forget (no question may be asked now, and `Changed` waits for the end of the command).
    Note(object, true, nullptr);
}

void MissingMediaIndex::OnStackChanged()
{
    NotifyIfChanged();
}

} // namespace RetroManager
