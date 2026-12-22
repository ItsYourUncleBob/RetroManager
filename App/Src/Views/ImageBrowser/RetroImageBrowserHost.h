#pragma once

#include <map>
#include <string>
#include <string_view>

#include "Signals.h"

namespace GenericData
{
class GDDocument;
class GDEEditorApplication;
class GDEMenuModel;
} // namespace GenericData

namespace RetroManager
{

class RetroImageBrowserPanel;
class RetroImageSource;

// The command "Retro.BrowseImage" ("Browse Image...") and the dockable panels it opens: one RetroImageBrowserPanel per image source,
// docked as a tab next to the other browsers (the editor's dynamic panels: closeable, remembered in the layout of the project). Browsing
// the same source again shows its panel. The command is in the "Collection" menu and in the project tree's context menu of a
// RetroImageSource, and is enabled while exactly one image source is selected. Panels are closed with the project.
class RetroImageBrowserHost : public GenericData::SignalReceiver
{
public:
    static constexpr std::string_view BrowseImageId = "Retro.BrowseImage";
    static constexpr std::string_view ImageSourceClassName = "RetroImageSource";
    // The id of a panel is this prefix and the id of the source.
    static constexpr std::string_view PanelIdPrefix = "ImageBrowser.";
    static constexpr std::string_view PanelKind = "ImageBrowser";

    explicit RetroImageBrowserHost(GenericData::GDEEditorApplication& editor);
    ~RetroImageBrowserHost() override;
    RetroImageBrowserHost(const RetroImageBrowserHost&) = delete;
    RetroImageBrowserHost& operator=(const RetroImageBrowserHost&) = delete;

    void BuildMenu(GenericData::GDEMenuModel& model) const;

    // The command: opens (or shows) the browser of the selected image source.
    void BrowseImage();
    bool CanBrowseImage() const;
    // Opens (or shows) the browser of this source; null (and a logged error) when the project has no usable path for it.
    RetroImageBrowserPanel* Browse(const RetroImageSource& source);
    // The open panel of a source id, or null.
    RetroImageBrowserPanel* PanelFor(const std::string& sourceId) const;
    std::size_t PanelCount() const { return m_panels.size(); }
    static std::string PanelIdOf(const std::string& sourceId);

private:
    RetroImageSource* SelectedSource() const;
    void OnPanelClosed(const std::string& panelId);
    void OnDocumentClosing(GenericData::GDDocument& document);
    void RemoveAllPanels();

    GenericData::GDEEditorApplication& m_editor;
    // Panel id -> the panel (owned by the dock layout).
    std::map<std::string, RetroImageBrowserPanel*> m_panels;
};

} // namespace RetroManager
