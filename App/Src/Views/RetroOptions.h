#pragma once

#include <filesystem>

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

public:
    // The title and the name of the class of the page in the Options dialog.
    static constexpr const char* PageTitle = "Retro Manager";
    static constexpr const char* PageClass = "RetroOptions";

    // Adds the page to the editor's Options dialog (once).
    static void AddPage(GenericData::GDEEditorApplication& editor);
    // The top-lists folder setting of the editor, or an empty path when it is not set (or the page is not there).
    [[nodiscard]] static std::filesystem::path TopListsFolderOf(GenericData::GDEEditorApplication& editor);

    RetroOptions();
    ~RetroOptions() override;
};

} // namespace RetroManager
