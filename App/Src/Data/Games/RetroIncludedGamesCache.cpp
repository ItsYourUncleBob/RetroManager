#include "Data/Games/RetroIncludedGamesCache.h"

#include "Data/Games/GamesData.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Games/RetroSystems.h"
#include "DDProperty.h"
#include "GDDocument.h"

namespace RetroManager
{

std::int32_t RetroIncludedGamesCache::Total(const GamesData& owner)
{
    GenericData::GDDocument* document = owner.Document();
    if (document == nullptr)
    {
        // Not in a document: nothing announces changes, so nothing is kept.
        m_valid = false;
        return owner.CountIncludedGames();
    }
    if (m_document != document || !m_propertyConnection.IsConnected() || !m_addedConnection.IsConnected() || !m_removingConnection.IsConnected())
        Connect(*document);
    if (!m_valid)
    {
        m_total = owner.CountIncludedGames();
        m_valid = true;
    }
    return m_total;
}

void RetroIncludedGamesCache::Connect(GenericData::GDDocument& document)
{
    m_propertyConnection.Disconnect();
    m_addedConnection.Disconnect();
    m_removingConnection.Disconnect();
    m_propertyConnection = document.PropertyChanged.Connect(this, &RetroIncludedGamesCache::OnPropertyChanged);
    m_addedConnection = document.ObjectAdded.Connect(this, &RetroIncludedGamesCache::OnObjectChanged);
    m_removingConnection = document.ObjectRemoving.Connect(this, &RetroIncludedGamesCache::OnObjectChanged);
    m_document = &document;
    m_valid = false;
}

void RetroIncludedGamesCache::OnPropertyChanged(GenericData::GDObject& object, const GenericData::DDProperty& property)
{
    if (property.Name() != "IsIncluded")
        return;
    if (dynamic_cast<RetroGame*>(&object) != nullptr || dynamic_cast<RetroSystem*>(&object) != nullptr)
        m_valid = false;
}

void RetroIncludedGamesCache::OnObjectChanged(GenericData::GDObject& object)
{
    if (dynamic_cast<RetroGame*>(&object) != nullptr || dynamic_cast<RetroSystem*>(&object) != nullptr || dynamic_cast<RetroSystems*>(&object) != nullptr)
        m_valid = false;
}

} // namespace RetroManager
