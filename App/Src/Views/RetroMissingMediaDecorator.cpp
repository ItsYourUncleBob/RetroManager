#include "Views/RetroMissingMediaDecorator.h"

#include "Application/GDEEditorApplication.h"
#include "DDProperty.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/RetroProject.h"
#include "Data/Scraper/ScraperData.h"
#include "Data/Scraper/ScraperGameMediaConfig.h"
#include "Documents/GDEDocumentManager.h"
#include "GDCommandStack.h"
#include "GDDocument.h"
#include "GDItem.h"
#include "Options/GDEOptionsStore.h"
#include "Scraper/Media/MissingMediaText.h"
#include "Scraper/Media/ScrapedSlotResolver.h"
#include "Tree/GDEProjectTree.h"
#include "Views/RetroOptions.h"
#include "Views/RetroScrapeCommands.h"

namespace RetroManager
{

using namespace GenericData;

namespace
{

// True when the subtree holds a configured image slot of a game.
bool HasGameSlot(const GDItem& item)
{
    for (const auto& child : item.Children())
        if (dynamic_cast<const ScraperGameMediaConfig*>(child.get()) != nullptr || HasGameSlot(*child))
            return true;
    return false;
}

bool HasConfiguredSlot(const GDDocument& document)
{
    for (const auto& child : document.Root()->Children())
        if (const auto* scraper = dynamic_cast<const ScraperData*>(child.get()))
            return HasGameSlot(*scraper);
    return false;
}

} // namespace

RetroMissingMediaDecorator::RetroMissingMediaDecorator(GDEEditorApplication& editor, RetroScrapeCommands& scrape) : m_editor(editor), m_scrape(scrape)
{
    m_openedConnection = m_editor.Documents().DocumentOpened.Connect(this, &RetroMissingMediaDecorator::OnDocumentOpened);
    m_closingConnection = m_editor.Documents().DocumentClosing.Connect(this, &RetroMissingMediaDecorator::OnDocumentClosing);
    m_stackConnection = m_editor.Stack().Changed.Connect(this, &RetroMissingMediaDecorator::OnStackChanged);
    m_cacheConnection = m_scrape.CacheChanged.Connect(this, &RetroMissingMediaDecorator::OnCacheChanged);
    ConnectOptions();
    if (GDEProjectTree* tree = m_editor.ProjectTree())
        tree->Model().SetDecorator(this);
    if (GDDocument* document = m_editor.Documents().Current())
        Attach(*document);
}

// The editor is not touched here: the extensions are a static that may outlive the editor (at exit its panels are gone already). Uninstall calls
// LeaveTree while the editor lives.
RetroMissingMediaDecorator::~RetroMissingMediaDecorator() = default;

void RetroMissingMediaDecorator::LeaveTree()
{
    if (GDEProjectTree* tree = m_editor.ProjectTree(); tree != nullptr && tree->Model().Decorator() == this)
        tree->Model().SetDecorator(nullptr);
}

void RetroMissingMediaDecorator::ConnectOptions()
{
    m_optionConnection.Disconnect();
    m_optionsDocument = m_editor.OptionsStore().DocumentOf(RetroOptions::PageClass);
    if (m_optionsDocument != nullptr)
        m_optionConnection = m_optionsDocument->PropertyChanged.Connect(this, &RetroMissingMediaDecorator::OnOptionChanged);
}

bool RetroMissingMediaDecorator::ShouldBeActive() const
{
    if (m_document == nullptr || !RetroOptions::ShowMissingMediaBadgesOf(m_editor))
        return false;
    const auto* project = dynamic_cast<const RetroProject*>(m_document->Root());
    return project != nullptr && !project->ScrapeCacheRoot().empty() && HasConfiguredSlot(*m_document);
}

void RetroMissingMediaDecorator::Attach(GDDocument& document)
{
    Detach();
    m_document = &document;
    m_index = std::make_unique<MissingMediaIndex>(document, &m_editor.Stack());
    m_indexConnection = m_index->Changed.Connect(this, &RetroMissingMediaDecorator::OnIndexChanged);
    m_active = ShouldBeActive();
    Changed.Emit(nullptr);
}

void RetroMissingMediaDecorator::Detach()
{
    m_indexConnection.Disconnect();
    m_index.reset();
    m_document = nullptr;
    const bool wasActive = m_active;
    m_active = false;
    if (wasActive)
        Changed.Emit(nullptr);
}

void RetroMissingMediaDecorator::Update()
{
    ConnectOptions();
    const bool active = ShouldBeActive();
    if (active != m_active)
    {
        m_active = active;
        Changed.Emit(nullptr);
    }
}

void RetroMissingMediaDecorator::OnDocumentOpened(GDDocument& document)
{
    Attach(document);
}

void RetroMissingMediaDecorator::OnDocumentClosing(GDDocument& document)
{
    if (&document == m_document)
        Detach();
}

void RetroMissingMediaDecorator::OnStackChanged()
{
    // A change of the scraper configuration or of the cache folder can switch the badges on or off; the index tells the tree about the rest.
    if (m_document != nullptr)
        Update();
}

void RetroMissingMediaDecorator::OnIndexChanged()
{
    if (m_active)
        Changed.Emit(nullptr);
}

void RetroMissingMediaDecorator::OnCacheChanged()
{
    // A run may have added or removed files: look at them again.
    if (m_index == nullptr)
        return;
    m_index->Rebuild();
    m_index->NotifyIfChanged();
}

void RetroMissingMediaDecorator::OnOptionChanged(GDObject& object, const DDProperty& property)
{
    (void)object;
    if (property.Name() == "ShowMissingMediaBadges")
        Update();
}

GDEProjectTreeDecoration RetroMissingMediaDecorator::Decorate(const GDItem& item) const
{
    GDEProjectTreeDecoration decoration;
    if (!m_active || m_index == nullptr)
        return decoration;
    std::optional<MediaPriority> worst;
    if (const auto* game = dynamic_cast<const RetroGame*>(&item))
        worst = m_index->Game(*game);
    else if (const auto* system = dynamic_cast<const RetroSystem*>(&item))
        worst = m_index->System(*system);
    if (worst)
    {
        decoration.suffix = MissingMediaText::Mark(*worst);
        decoration.suffixColorToken = MissingMediaText::ColorToken(*worst);
    }
    return decoration;
}

std::string RetroMissingMediaDecorator::ToolTip(const GDItem& item) const
{
    if (!m_active || m_index == nullptr || m_document == nullptr)
        return {};
    if (const auto* game = dynamic_cast<const RetroGame*>(&item))
    {
        if (!m_index->Game(*game))
            return {};
        ScrapedSlotResolver resolver(*m_document);
        const ResolvedSlots resolved = resolver.ResolveGame(*game, false);
        std::vector<MissingMediaText::MissingSlot> missing;
        for (const ResolvedSlot& slot : resolved.slots)
            if (!slot.isMix && !slot.resolved)
                missing.push_back({slot.slotName, slot.priority});
        return MissingMediaText::GameTooltip(std::move(missing));
    }
    if (const auto* system = dynamic_cast<const RetroSystem*>(&item))
    {
        if (!m_index->System(*system))
            return {};
        std::size_t counts[3] = {0, 0, 0};
        for (const auto& child : system->Children())
            if (const auto* game = dynamic_cast<const RetroGame*>(child.get()))
                if (const auto worst = m_index->Game(*game))
                    ++counts[static_cast<int>(*worst)];
        return MissingMediaText::SystemTooltip(counts[2], counts[1], counts[0]);
    }
    return {};
}

} // namespace RetroManager
