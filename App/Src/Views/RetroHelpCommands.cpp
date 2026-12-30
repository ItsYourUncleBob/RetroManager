#include "Views/RetroHelpCommands.h"

#include <system_error>

#include "Application/GDEEditorApplication.h"
#include "Application/GDEEditorMenus.h"
#include "Commands/GDECommandRegistry.h"
#include "Log.h"
#include "Options/GDEAboutExtras.h"
#include "Views/RetroCommandRegistration.h"

// CMake bakes `git describe --always --dirty` of this repository into this one source file at configure time.
#ifndef RETRO_GIT_DESCRIBE
#define RETRO_GIT_DESCRIBE "unknown"
#endif

namespace RetroManager
{

using namespace GenericData;

RetroHelpCommands::RetroHelpCommands(GDEEditorApplication& editor) : m_editor(editor)
{
    GDECommand* command = RetroCommandRegistration::Obtain(editor.Application().Commands(), std::string(HelpId), "RetroManager Help",
                                                           "Show the help pages of RetroManager");
    command->Bind(this, &RetroHelpCommands::ShowHelp);
    editor.Menus().AddCommand("Help", std::string(HelpId), GDEMenuPlace::Before, "Help.About");

    GDEAboutExtras extras;
    extras.version = Version();
    extras.lines.push_back("Released under the MIT licence.");
    extras.noticesFile = NoticesPath();
    extras.noticesButton = "Licence Notices";
    editor.SetAboutExtras(std::move(extras));
}

RetroHelpCommands::~RetroHelpCommands() = default;

std::string RetroHelpCommands::Version()
{
    return RETRO_GIT_DESCRIBE;
}

std::filesystem::path RetroHelpCommands::HelpFolder() const
{
    std::error_code ec;
    for (const std::filesystem::path& root : m_editor.Options().application.applicationAssetRoots)
    {
        if (std::filesystem::is_regular_file(root / "Help" / IndexFile, ec))
            return root / "Help";
    }
    return {};
}

std::filesystem::path RetroHelpCommands::NoticesPath() const
{
    std::error_code ec;
    for (const std::filesystem::path& root : m_editor.Options().application.applicationAssetRoots)
    {
        const std::filesystem::path candidate = (root / ".." / ".." / NoticesFile).lexically_normal();
        if (std::filesystem::is_regular_file(candidate, ec))
            return candidate;
    }
    return {};
}

void RetroHelpCommands::ShowHelp()
{
    const std::filesystem::path folder = HelpFolder();
    if (folder.empty())
    {
        Log::Warning() << "RetroManager Help: the help pages (App/Assets/Help) were not found next to the program";
        m_editor.ShowStatusMessage("RetroManager Help: the help pages were not found");
        return;
    }
    m_editor.ShowMarkdown(folder / IndexFile, "RetroManager Help");
}

} // namespace RetroManager
