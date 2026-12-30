#pragma once

#include <filesystem>
#include <string>
#include <string_view>

#include "Signals.h"

namespace GenericData
{
class GDEEditorApplication;
} // namespace GenericData

namespace RetroManager
{

// Help for the user: the command "Retro.Help" ("RetroManager Help", Help menu, before About) shows the Markdown pages of the application's
// `Help` asset folder in the library's Markdown window, starting at `index.md`; and the information Help > About shows (the program's version, its
// MIT licence line, and a button that opens THIRD-PARTY-NOTICES.md in the same window). The pages and the notices are found from the application
// asset folder (`App/Assets` in the source tree and in a package): the notices are two folders above it, beside the executable of a package.
class RetroHelpCommands : public GenericData::SignalReceiver
{
public:
    static constexpr std::string_view HelpId = "Retro.Help";
    static constexpr const char* IndexFile = "index.md";
    static constexpr const char* NoticesFile = "THIRD-PARTY-NOTICES.md";

    explicit RetroHelpCommands(GenericData::GDEEditorApplication& editor);
    ~RetroHelpCommands() override;
    RetroHelpCommands(const RetroHelpCommands&) = delete;
    RetroHelpCommands& operator=(const RetroHelpCommands&) = delete;

    // Shows the help index (or the page that is open). Says so in the log and the status bar when the pages are not found.
    void ShowHelp();

    // The folder of the help pages and its index, or an empty path when there is none.
    [[nodiscard]] std::filesystem::path HelpFolder() const;
    // THIRD-PARTY-NOTICES.md, or an empty path when there is none.
    [[nodiscard]] std::filesystem::path NoticesPath() const;
    // The version Help > About shows ("unknown" when the build did not know one).
    [[nodiscard]] static std::string Version();

private:
    GenericData::GDEEditorApplication& m_editor;
};

} // namespace RetroManager
