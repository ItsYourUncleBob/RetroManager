// <ostream> first: doctest only forward-declares std::ostream, which string_view stringification needs complete.
#include <ostream>

#include <doctest/doctest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "Commands/GDECommandRegistry.h"
#include "Application/GDEEditorMenus.h"
#include "Dialogs/GDEDialog.h"
#include "Dialogs/GDEMarkdownDialog.h"
#include "Markdown/GDEMarkdownBrowser.h"
#include "Markdown/GDEMarkdownParser.h"
#include "Menus/GDEMenuModel.h"
#include "Options/GDEAboutDialog.h"
#include "UiTestSupport.h"
#include "Views/RetroHelpCommands.h"
#include "Widgets/GDEButton.h"

using namespace GenericData;
using namespace RetroManager;
using namespace RetroManagerTests;

namespace
{

namespace fs = std::filesystem;

fs::path HelpFolder()
{
    return fs::path(RETRO_ASSETS_DIR) / "Help";
}

// The notices page of the repository: two folders above the application asset folder.
fs::path NoticesFile()
{
    return (fs::path(RETRO_ASSETS_DIR) / ".." / ".." / "THIRD-PARTY-NOTICES.md").lexically_normal();
}

std::string ReadAll(const fs::path& file)
{
    std::ifstream in(file, std::ios::binary);
    std::stringstream text;
    text << in.rdbuf();
    return text.str();
}

std::vector<fs::path> Pages()
{
    std::vector<fs::path> pages;
    for (const auto& entry : fs::directory_iterator(HelpFolder()))
    {
        if (entry.is_regular_file() && entry.path().extension() == ".md")
            pages.push_back(entry.path());
    }
    std::ranges::sort(pages);
    return pages;
}

// "&Curation" and "Open..." as the user reads them: "Curation", "Open".
std::string Plain(std::string text)
{
    std::erase(text, '&');
    while (text.ends_with("."))
        text.pop_back();
    return text;
}

// Every `**Menu > Entry**` of a page, whitespace (a line break inside the bold text) as single spaces.
std::vector<std::string> MenuPaths(const std::string& text)
{
    std::vector<std::string> paths;
    static const std::regex bold(R"(\*\*([^*]+)\*\*)");
    for (std::sregex_iterator it(text.begin(), text.end(), bold), end; it != end; ++it)
    {
        std::string inner = (*it)[1].str();
        if (inner.find(" > ") == std::string::npos)
            continue;
        std::string normal;
        bool space = false;
        for (const char c : inner)
        {
            if (c == ' ' || c == '\n' || c == '\r' || c == '\t')
            {
                space = true;
                continue;
            }
            if (space && !normal.empty())
                normal += ' ';
            space = false;
            normal += c;
        }
        paths.push_back(normal);
    }
    return paths;
}

std::vector<std::string> Split(const std::string& path)
{
    std::vector<std::string> parts;
    std::size_t at = 0;
    for (;;)
    {
        const std::size_t next = path.find(" > ", at);
        parts.push_back(path.substr(at, next == std::string::npos ? std::string::npos : next - at));
        if (next == std::string::npos)
            break;
        at = next + 3;
    }
    return parts;
}

// True when the menu path names a real entry of the menus of the running editor: the menu, the submenus, and a command whose label matches.
bool PathExists(UiFixture& f, const std::string& path)
{
    const std::vector<std::string> parts = Split(path);
    if (parts.size() < 2)
        return false;
    GDEMenuModel model;
    static const std::set<std::string> standard = {"File", "Edit", "View", "Tools", "Help"};
    if (standard.contains(parts[0]))
        f.editor->Menus().BuildMenu(parts[0], model);
    else if (parts[0] == "Collection")
        RetroEditorExtensions::Install(*f.editor).BuildMenu("Collection", model);
    else
        return false;
    const std::vector<GDEMenuItem>* items = &model.Items();
    for (std::size_t i = 1; i < parts.size(); ++i)
    {
        const GDEMenuItem* found = nullptr;
        for (const GDEMenuItem& item : *items)
        {
            if (item.kind == GDEMenuItem::Kind::Submenu && Plain(item.label) == parts[i])
                found = &item;
            else if (item.kind == GDEMenuItem::Kind::Command)
            {
                const GDECommand* command = f.editor->Application().Commands().Find(item.commandId);
                const std::string label = item.label.empty() && command != nullptr ? command->Label() : item.label;
                if (Plain(label) == parts[i])
                    found = &item;
            }
            if (found != nullptr)
                break;
        }
        if (found == nullptr)
            return false;
        if (i + 1 == parts.size())
            return found->kind == GDEMenuItem::Kind::Command;
        if (found->kind != GDEMenuItem::Kind::Submenu)
            return false;
        items = &found->children;
    }
    return false;
}

} // namespace

TEST_CASE("Help: the pages of the plan exist and every one parses to a document with a title")
{
    const std::set<std::string> expected = {"index.md",           "getting-started.md",         "sources-and-import.md", "curation.md",
                                           "scraping-images.md", "text-metadata.md",           "videos-and-manuals.md", "mixes-and-marquees.md",
                                           "export-and-destinations.md", "legacy-projects.md", "keyboard-and-menus.md", "troubleshooting.md"};
    std::set<std::string> found;
    for (const fs::path& page : Pages())
    {
        found.insert(page.filename().string());
        const GDEMarkdownDocument document = GDEMarkdownParser::Parse(ReadAll(page));
        INFO(page.filename().string());
        CHECK_FALSE(document.blocks.empty());
        CHECK_FALSE(document.Title().empty());
        // No machine path or user name in a page.
        const std::string text = ReadAll(page);
        CHECK(text.find(":\\") == std::string::npos);
        CHECK(text.find("/Users/") == std::string::npos);
    }
    CHECK(found == expected);
}

TEST_CASE("Help: every internal link of every page leads to a page (and heading) that exists, and every page is linked from the index")
{
    std::set<std::string> linkedFromIndex;
    for (const fs::path& page : Pages())
    {
        const GDEMarkdownDocument document = GDEMarkdownParser::Parse(ReadAll(page));
        for (const std::string& href : document.links)
        {
            INFO(page.filename().string() << " -> " << href);
            const GDEMarkdownLinkTarget target = GDEMarkdownBrowser::ResolveLink(page, href);
            if (target.kind == GDEMarkdownLinkTarget::Kind::External)
                continue;
            fs::path file = target.kind == GDEMarkdownLinkTarget::Kind::Anchor ? page : target.path;
            REQUIRE(fs::is_regular_file(file));
            if (!target.anchor.empty())
            {
                const std::vector<std::string> slugs = GDEMarkdownParser::Parse(ReadAll(file)).Slugs();
                CHECK(std::ranges::find(slugs, target.anchor) != slugs.end());
            }
            if (page.filename() == "index.md")
                linkedFromIndex.insert(file.filename().string());
        }
    }
    for (const fs::path& page : Pages())
    {
        if (page.filename() != "index.md")
        {
            INFO(page.filename().string());
            CHECK(linkedFromIndex.contains(page.filename().string()));
        }
    }
}

TEST_CASE("Help: every menu path written as **Menu > Entry** names an entry of the menus, so a renamed command shows here")
{
    UiFixture f(true, true);
    std::size_t checked = 0;
    for (const fs::path& page : Pages())
    {
        for (const std::string& path : MenuPaths(ReadAll(page)))
        {
            INFO(page.filename().string() << ": " << path);
            CHECK(PathExists(f, path));
            ++checked;
        }
    }
    // The pages do quote menu paths (a page that quotes none would pass this test for nothing).
    CHECK(checked >= 40);
}

TEST_CASE("Help: the path check refuses a made-up path")
{
    UiFixture f(true, true);
    CHECK(PathExists(f, "Collection > Curation > Include All"));
    CHECK(PathExists(f, "File > Import Legacy Project"));
    CHECK_FALSE(PathExists(f, "Collection > Curation > Include Everything"));
    CHECK_FALSE(PathExists(f, "Collection > Nowhere > Include All"));
    CHECK_FALSE(PathExists(f, "Collection > Curation"));
    CHECK_FALSE(PathExists(f, "Elsewhere > Import Data"));
}

TEST_CASE("Help: the Help command is in the Help menu and opens the index in the Markdown window")
{
    UiFixture f(true, false);
    RetroEditorExtensions& extensions = RetroEditorExtensions::Install(*f.editor);
    const GDECommand* command = f.editor->Application().Commands().Find(RetroHelpCommands::HelpId);
    REQUIRE(command != nullptr);
    CHECK(command->Label() == "RetroManager Help");
    CHECK(command->IsEnabled());
    GDEMenuModel help;
    f.editor->Menus().BuildMenu("Help", help);
    const int helpIndex = help.IndexOfCommand(std::string(RetroHelpCommands::HelpId));
    REQUIRE(helpIndex >= 0);
    CHECK(helpIndex < help.IndexOfCommand("Help.About"));

    CHECK(f.editor->MarkdownDialog() == nullptr);
    f.editor->Application().Commands().Find(RetroHelpCommands::HelpId)->Execute();
    f.Settle();
    REQUIRE(f.editor->MarkdownDialog() != nullptr);
    CHECK(f.editor->MarkdownDialog()->Browser()->CurrentFile().filename() == "index.md");
    CHECK(f.editor->MarkdownDialog()->Browser()->Title() == "RetroManager Help");
    CHECK(fs::weakly_canonical(extensions.Help().HelpFolder()) == fs::weakly_canonical(HelpFolder()));

    // A link of the index leads to another page of the window.
    CHECK(f.editor->MarkdownDialog()->Browser()->Open(HelpFolder() / "getting-started.md"));
    CHECK(f.editor->MarkdownDialog()->Browser()->Title() == "Getting started: a first project");
    f.editor->MarkdownDialog()->Close(GDEDialogResult::Close);
    f.Settle();
}

TEST_CASE("About: the program, its version, the MIT licence line and a button that opens the notices page")
{
    UiFixture f(true, false);
    RetroEditorExtensions& extensions = RetroEditorExtensions::Install(*f.editor);
    // The notices page parses and names the main components.
    const std::string notices = ReadAll(NoticesFile());
    REQUIRE_FALSE(notices.empty());
    const GDEMarkdownDocument document = GDEMarkdownParser::Parse(notices);
    CHECK(document.Title() == "Third-party notices");
    for (const char* component : {"SDL3", "SDL3_ttf", "FreeType", "HarfBuzz", "yyjson", "lunasvg", "md4c", "pugixml", "miniz", "Inter", "JetBrains Mono", "Material Symbols"})
    {
        INFO(component);
        CHECK(notices.find(component) != std::string::npos);
    }
    CHECK(fs::weakly_canonical(extensions.Help().NoticesPath()) == fs::weakly_canonical(NoticesFile()));

    f.editor->Application().Commands().Find("Help.About")->Execute();
    f.Settle();
    GDEAboutDialog* about = f.editor->AboutDialog();
    REQUIRE(about != nullptr);
    CHECK(about->ApplicationTitle() == "Retro Manager");
    CHECK(about->Lines()[1] == "Version " + RetroHelpCommands::Version());
    CHECK(about->Lines()[2] == "Released under the MIT licence.");
    REQUIRE(about->NoticesButton() != nullptr);
    about->NoticesButton()->Click();
    f.Settle();
    CHECK(f.editor->AboutDialog() == nullptr);
    REQUIRE(f.editor->MarkdownDialog() != nullptr);
    CHECK(f.editor->MarkdownDialog()->Browser()->Title() == "Third-party notices");
    f.editor->MarkdownDialog()->Close(GDEDialogResult::Close);
    f.Settle();
}
