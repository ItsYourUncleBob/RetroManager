#include "Views/ImageBrowser/RetroImageBrowserHost.h"

#include "Views/RetroCommandRegistration.h"

#include <algorithm>

#include "Application/GDEEditorApplication.h"
#include "Commands/GDECommandRegistry.h"
#include "Data/Games/RetroImageSource.h"
#include "Documents/GDEDocumentManager.h"
#include "GDDocument.h"
#include "GDObject.h"
#include "GDSelection.h"
#include "Import/ImportSnapshotBuilder.h"
#include "Log.h"
#include "Menus/GDEMenuModel.h"
#include "Path.h"
#include "Tree/GDEProjectTree.h"
#include "Views/ImageBrowser/RetroImageBrowserOptions.h"
#include "Views/ImageBrowser/RetroImageBrowserPanel.h"

namespace RetroManager
{

using namespace GenericData;

RetroImageBrowserHost::RetroImageBrowserHost(GDEEditorApplication& editor) : m_editor(editor)
{
    GDECommand* command = RetroCommandRegistration::Obtain(
        editor.Application().Commands(), std::string(BrowseImageId), "Browse Image...",
        "Open the disk image of the selected source: its partitions, files and a preview, and export files out of it");
    command->Bind(this, &RetroImageBrowserHost::BrowseImage, &RetroImageBrowserHost::CanBrowseImage);
    if (GDEProjectTree* tree = editor.ProjectTree())
        tree->AddContextCommand(std::string(BrowseImageId), std::string(ImageSourceClassName));
    editor.PanelClosed.Connect(this, &RetroImageBrowserHost::OnPanelClosed);
    editor.Documents().DocumentClosing.Connect(this, &RetroImageBrowserHost::OnDocumentClosing);
}

RetroImageBrowserHost::~RetroImageBrowserHost() = default;

void RetroImageBrowserHost::BuildMenu(GDEMenuModel& model) const
{
    model.AddSeparator();
    model.AddCommand(std::string(BrowseImageId));
}

RetroImageSource* RetroImageBrowserHost::SelectedSource() const
{
    const std::vector<GDObject*>& selected = m_editor.Selection().Objects();
    if (selected.size() != 1)
        return nullptr;
    return dynamic_cast<RetroImageSource*>(selected.front());
}

bool RetroImageBrowserHost::CanBrowseImage() const
{
    return SelectedSource() != nullptr;
}

void RetroImageBrowserHost::BrowseImage()
{
    if (const RetroImageSource* source = SelectedSource())
        Browse(*source);
}

std::string RetroImageBrowserHost::PanelIdOf(const std::string& sourceId)
{
    return std::string(PanelIdPrefix) + sourceId;
}

RetroImageBrowserPanel* RetroImageBrowserHost::PanelFor(const std::string& sourceId) const
{
    const auto found = m_panels.find(PanelIdOf(sourceId));
    return found == m_panels.end() ? nullptr : found->second;
}

RetroImageBrowserPanel* RetroImageBrowserHost::Browse(const RetroImageSource& source)
{
    GDDocument* document = m_editor.Documents().Current();
    if (document == nullptr)
        return nullptr;
    const std::string id = source.Id().ToString();
    const std::string panelId = PanelIdOf(id);
    if (RetroImageBrowserPanel* existing = PanelFor(id))
    {
        m_editor.ShowPanel(panelId);
        return existing;
    }

    // The path as the import resolves it (relative paths against the project folder), and the folder sources not to write into.
    RetroImageBrowserOptions options;
    options.title = source.Name();
    bool found = false;
    for (const ImportSourceInfo& info : ImportSnapshotBuilder::SourcesOf(*document))
    {
        if (info.id == source.Id())
        {
            options.imagePath = info.location;
            found = true;
        }
        else if (!info.isImage && !info.location.empty())
            options.protectedFolders.emplace_back(info.name, info.location);
    }
    if (!found || options.imagePath.empty())
    {
        Log::Error() << "Browse Image: the source '" << source.Name() << "' has no image file set";
        return nullptr;
    }
    auto panel = std::make_unique<RetroImageBrowserPanel>(m_editor, std::move(options));
    RetroImageBrowserPanel* raw = panel.get();
    m_editor.AddDynamicPanel(panelId, std::string(PanelKind), "Image: " + source.Name(), std::move(panel), "file_open", true, std::string(GDEEditorApplication::PropertiesPanelId));
    m_panels.emplace(panelId, raw);
    m_editor.ShowPanel(panelId);
    return raw;
}

void RetroImageBrowserHost::OnPanelClosed(const std::string& panelId)
{
    m_panels.erase(panelId);
}

void RetroImageBrowserHost::OnDocumentClosing(GDDocument& document)
{
    (void)document;
    RemoveAllPanels();
}

void RetroImageBrowserHost::RemoveAllPanels()
{
    std::map<std::string, RetroImageBrowserPanel*> panels;
    panels.swap(m_panels);
    for (const auto& [id, panel] : panels)
        m_editor.RemovePanel(id);
}

} // namespace RetroManager
