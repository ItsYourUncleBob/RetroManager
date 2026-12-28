#include "Views/RetroMixCommands.h"

#include <format>

#include "Application/GDEEditorApplication.h"
#include "Commands/GDECommandRegistry.h"
#include "Dialogs/GDEMessageDialog.h"
#include "Documents/GDEDocumentManager.h"
#include "GDDocument.h"
#include "GDSelection.h"
#include "Imaging/MarqueeMixTemplate.h"
#include "Log.h"
#include "Menus/GDEMenuModel.h"
#include "Tree/GDEProjectTree.h"
#include "Views/Jobs/RetroJobLog.h"
#include "Views/RetroCommandRegistration.h"
#include "Views/RetroScrapeCommands.h"
#include "Views/RetroServiceCommands.h"

namespace RetroManager
{

using namespace GenericData;

RetroMixCommands::RetroMixCommands(GDEEditorApplication& editor, RetroServiceCommands& services, RetroScrapeCommands& scrape)
    : m_editor(editor), m_services(services), m_scrape(scrape)
{
    Register(editor, AddMarqueeMixId, "Add Marquee Mix",
             "Add a marquee mix to the project as a starting point: the Pixelcade marquee, or the game's logo over its fan art, or over a colour, as a 1920 x 360 picture "
             "published as the output \"marquee\"; one undo step",
             &RetroMixCommands::AddMarqueeMix, &RetroMixCommands::CanAddMarqueeMix);
    if (GDEProjectTree* tree = editor.ProjectTree())
        tree->AddContextCommand(std::string(AddMarqueeMixId), std::string(MixesClassName));
}

RetroMixCommands::~RetroMixCommands() = default;

void RetroMixCommands::Register(GDEEditorApplication& editor, std::string_view id, const char* label, const char* description, void (RetroMixCommands::*run)(),
                                bool (RetroMixCommands::*can)() const)
{
    GDECommand* command = RetroCommandRegistration::Obtain(editor.Application().Commands(), std::string(id), label, description);
    command->Bind(this, run, can);
}

void RetroMixCommands::BuildMenu(GDEMenuModel& model) const
{
    GDEMenuModel submenu;
    submenu.AddCommand(std::string(AddMarqueeMixId));
    model.AddSubmenu(std::string(MenuTitle), submenu);
}

bool RetroMixCommands::CanAddMarqueeMix() const
{
    return m_editor.Documents().Current() != nullptr && m_message == nullptr && !m_scrape.IsBusy() && m_services.IsIdle();
}

void RetroMixCommands::AddMarqueeMix()
{
    if (!CanAddMarqueeMix())
        return;
    GDDocument* document = m_editor.Documents().Current();
    const std::string command = "Add Marquee Mix";
    auto added = MarqueeMixTemplate::Add(*document, m_editor.Stack());
    if (!added)
    {
        Fail(command, added.error().ToString());
        return;
    }
    std::string text = command + ": added the mix \"" + added->mixName + "\" (1920 x 360: the Pixelcade marquee, else the logo over fan art, else the logo over a colour) with its three sources";
    if (added->configAdded)
        text += " and the mix configuration \"" + added->configName + "\" (output tag \"" + std::string(MarqueeMixTemplate::OutputTag) + "\") in " + added->gameConfigName;
    for (const std::string& note : added->notes)
        text += "\n  note: " + note;
    Report(text, text.substr(0, text.find('\n')));
    ++m_runCount;
    // The new mix is shown in the Mix tab.
    if (GDObject* mix = document->Find(added->mixId))
        m_editor.Selection().Set({mix});
}

void RetroMixCommands::Fail(const std::string& command, const std::string& text)
{
    Log::Error() << command << ": " << text;
    m_lastLog = command + ": " + text;
    m_lastStatus = m_lastLog;
    m_editor.ShowStatusMessage(m_lastStatus);
    m_message = m_editor.Application().AddWindow(std::make_unique<GDEMessageDialog>(m_editor.MainWindow(), command, GDEMessageIcon::Error, text));
    m_message->AddButton("Close", GDEDialogResult::Close, true);
    m_messageClosed = m_message->Closed.Connect(this, &RetroMixCommands::OnMessageClosed);
    m_message->Open();
}

void RetroMixCommands::OnMessageClosed(GDEDialogResult result)
{
    (void)result;
    m_message = nullptr;
}

void RetroMixCommands::Report(const std::string& text, const std::string& status)
{
    RetroJobLog::WriteSummary(text);
    m_lastLog = text;
    m_lastStatus = status;
    m_editor.ShowStatusMessage(status);
}

} // namespace RetroManager
