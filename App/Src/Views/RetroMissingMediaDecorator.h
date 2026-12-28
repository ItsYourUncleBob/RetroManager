#pragma once

#include <memory>
#include <string>

#include "Scraper/Media/MissingMediaIndex.h"
#include "Tree/GDEProjectTreeDecorator.h"
#include "Signals.h"

namespace GenericData
{
class DDProperty;
class GDDocument;
class GDEEditorApplication;
class GDObject;
} // namespace GenericData

namespace RetroManager
{

class RetroScrapeCommands;

// The project tree's badges for missing media: a short coloured mark after the name of a game (the worst priority among the configured slots with no
// image: " [H]" in the error colour, " [M]" in the warning colour, " [L]" muted) and of a system (the worst of its effectively included games), and a
// tooltip that says what is missing ("Missing: Box Front (High), Screenshot (Low)"). The tokens are the theme's. Games that are not effectively
// included show nothing, whatever they miss.
//
// Driven by MissingMediaIndex over the open project and the editor's command stack: the index computes a game when its row is asked about (the tree asks
// for the rows it paints) and remembers the answer until the project changes that game; Decorate does no work of its own. The badges are shown only
// while the project has a scrape cache folder and at least one configured slot (a ScraperGameMediaConfig), and the option "Show missing media badges"
// of the Retro Manager page is on. The decorator repaints the tree when the index forgets something, when a run changed the cache
// (RetroScrapeCommands::CacheChanged: the files are looked at again), when the option changes and when the project opens or closes.
//
// Main thread only.
class RetroMissingMediaDecorator : public GenericData::GDEProjectTreeDecorator
{
public:
    // Installs itself in the editor's project tree (when there is one). The editor and `scrape` must outlive it.
    RetroMissingMediaDecorator(GenericData::GDEEditorApplication& editor, RetroScrapeCommands& scrape);
    ~RetroMissingMediaDecorator() override;

    [[nodiscard]] GenericData::GDEProjectTreeDecoration Decorate(const GenericData::GDItem& item) const override;
    [[nodiscard]] std::string ToolTip(const GenericData::GDItem& item) const override;

    // Whether badges are shown now (an open project with a cache folder and a configured slot, and the option on).
    [[nodiscard]] bool IsActive() const { return m_active; }
    // The index of the open project, or null without one (tests read its statistics).
    [[nodiscard]] MissingMediaIndex* Index() const { return m_index.get(); }
    // Looks at the project and the option again (what the signals do).
    void Update();
    // Takes the decorator out of the project tree (the editor must be alive); the destructor does not, so that it is safe at exit.
    void LeaveTree();

private:
    void OnDocumentOpened(GenericData::GDDocument& document);
    void OnDocumentClosing(GenericData::GDDocument& document);
    void OnStackChanged();
    void OnIndexChanged();
    void OnCacheChanged();
    void OnOptionChanged(GenericData::GDObject& object, const GenericData::DDProperty& property);
    void Attach(GenericData::GDDocument& document);
    void Detach();
    void ConnectOptions();
    [[nodiscard]] bool ShouldBeActive() const;

    GenericData::GDEEditorApplication& m_editor;
    RetroScrapeCommands& m_scrape;
    GenericData::GDDocument* m_document = nullptr;
    GenericData::GDDocument* m_optionsDocument = nullptr;
    std::unique_ptr<MissingMediaIndex> m_index;
    bool m_active = false;
    GenericData::Connection m_openedConnection;
    GenericData::Connection m_closingConnection;
    GenericData::Connection m_stackConnection;
    GenericData::Connection m_indexConnection;
    GenericData::Connection m_cacheConnection;
    GenericData::Connection m_optionConnection;
};

} // namespace RetroManager
