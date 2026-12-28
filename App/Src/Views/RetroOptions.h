#pragma once

#include <filesystem>

#include "Curation/BulkOptions.h"
#include "Data/RetroDataBase.h"
#include "Options/GDEOptionsObject.h"

namespace GenericData
{
class GDEEditorApplication;
}

namespace RetroManager
{

using GenericData::GDEOptionsObject;

// The application settings of RetroManager, one page of the library's Options dialog ("Retro Manager"), kept with the other options in the
// user settings (never in a project, never in the repository).
class RetroOptions : public GDEOptionsObject
{
    GD_CLASS(RetroOptions, GDEOptionsObject)

    GD_PROPERTY(std::string, TopListsFolder, "")
    GD_ATTR_WIDGET(TopListsFolder, "Folder")
    GD_ATTR_GROUP(TopListsFolder, "Curation")
    GD_ATTR_TOOLTIP(TopListsFolder, "The folder of the top-games lists (one .txt file per system) that Filter By List File opens in; the lists stay outside the project")

    // --- Exclude Low Rated (BulkPlanner) ---
    GD_PROPERTY(float, LowRatedBelow, 0.4f)
    GD_ATTR_WIDGET(LowRatedBelow, "Slider,Min=0,Max=1,Step=0.05,Decimals=2")
    GD_ATTR_GROUP(LowRatedBelow, "Curation")
    GD_ATTR_TOOLTIP(LowRatedBelow, "Exclude Low Rated excludes the included games whose Rating is below this (the Rating runs from 0 to 1)")
    GD_PROPERTY_LIST(std::string, KeepCompanies)
    GD_ATTR_GROUP(KeepCompanies, "Curation")
    GD_ATTR_TOOLTIP(KeepCompanies, "Exclude Low Rated keeps a game whose developer or publisher contains one of these words (any case), however low its rating")
    GD_PROPERTY(bool, ExcludeUnrated, false)
    GD_ATTR_GROUP(ExcludeUnrated, "Curation")
    GD_ATTR_TOOLTIP(ExcludeUnrated, "A game with Rating 0 has no rating. Exclude Low Rated keeps such games unless this is on (the old tool excluded them)")

    // --- the project tree ---
    GD_PROPERTY(bool, ShowMissingMediaBadges, true)
    GD_ATTR_GROUP(ShowMissingMediaBadges, "Project Tree")
    GD_ATTR_TOOLTIP(ShowMissingMediaBadges, "Mark the games and systems that miss media in the project tree: [H], [M] or [L] by the worst priority of the missing images (only with a scrape cache folder and a configured image slot)")

public:
    // The title and the name of the class of the page in the Options dialog.
    static constexpr const char* PageTitle = "Retro Manager";
    static constexpr const char* PageClass = "RetroOptions";

    // Adds the page to the editor's Options dialog (once).
    static void AddPage(GenericData::GDEEditorApplication& editor);
    // The top-lists folder setting of the editor, or an empty path when it is not set (or the page is not there).
    [[nodiscard]] static std::filesystem::path TopListsFolderOf(GenericData::GDEEditorApplication& editor);

    // The Exclude Low Rated settings of the editor; the defaults when the page is not there.
    [[nodiscard]] static BulkOptions BulkOptionsOf(GenericData::GDEEditorApplication& editor);

    // Whether the project tree shows the missing-media badges (on when the page is not there).
    [[nodiscard]] static bool ShowMissingMediaBadgesOf(GenericData::GDEEditorApplication& editor);

    RetroOptions();
    ~RetroOptions() override;
};

} // namespace RetroManager
