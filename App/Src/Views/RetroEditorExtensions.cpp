#include "Views/RetroEditorExtensions.h"

#include <format>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "Application/GDEEditorApplication.h"
#include "Commands/GDECommandRegistry.h"
#include "Documents/GDEDocumentManager.h"
#include "GDDocument.h"
#include "GDItem.h"
#include "Log.h"
#include "Menus/GDEMenuModel.h"
#include "Tree/GDEProjectTree.h"
#include "Systems/RetroSystemAdder.h"
#include "Systems/RetroSystemTableService.h"
#include "Views/RetroAddSystemsDialog.h"

namespace RetroManager
{

using namespace GenericData;

RetroEditorExtensions::RetroEditorExtensions(GDEEditorApplication& editor) : m_editor(editor)
{
    GDECommandRegistry& commands = editor.Application().Commands();
    GDECommand* command = commands.Find(AddSystemsCommandId);
    if (command == nullptr)
    {
        command = commands.Register(std::string(AddSystemsCommandId), "Add &Systems...");
        command->SetDescription("Add systems of the system table to the project");
    }
    command->Bind(this, &RetroEditorExtensions::AddSystems, &RetroEditorExtensions::CanAddSystems);
    editor.AddMenu(std::string(MenuName), "&Collection", this, "Help");
    if (GDEProjectTree* tree = editor.ProjectTree())
    {
        tree->AddContextCommand(std::string(AddSystemsCommandId), std::string(SystemsClassName));
    }
}

RetroEditorExtensions::~RetroEditorExtensions() = default;

RetroEditorExtensions& RetroEditorExtensions::Install(GDEEditorApplication& editor)
{
    s_instance.reset();
    s_instance.reset(new RetroEditorExtensions(editor));
    return *s_instance;
}

void RetroEditorExtensions::Uninstall()
{
    s_instance.reset();
}

bool RetroEditorExtensions::CanAddSystems() const
{
    GDDocument* document = m_editor.Documents().Current();
    return document != nullptr && m_dialog == nullptr && RetroSystemTableService::HasTable() && RetroSystemAdder::FindContainer(*document) != nullptr;
}

void RetroEditorExtensions::AddSystems()
{
    if (!CanAddSystems())
        return;
    GDItem* container = RetroSystemAdder::FindContainer(*m_editor.Documents().Current());
    m_dialog = m_editor.Application().AddWindow(
        std::make_unique<RetroAddSystemsDialog>(m_editor.MainWindow(), RetroSystemAdder::MissingSystems(RetroSystemTableService::Table(), *container)));
    m_closed = m_dialog->Closed.Connect(this, &RetroEditorExtensions::OnDialogClosed);
    m_dialog->Open();
}

void RetroEditorExtensions::OnDialogClosed(GDEDialogResult result)
{
    RetroAddSystemsDialog* dialog = m_dialog;
    m_dialog = nullptr;
    if (result != GDEDialogResult::Ok || dialog == nullptr)
        return;
    GDDocument* document = m_editor.Documents().Current();
    GDItem* container = document != nullptr ? RetroSystemAdder::FindContainer(*document) : nullptr;
    if (container == nullptr)
    {
        Log::Error() << "Add Systems: the project was closed while the dialog was open, so nothing was added";
        return;
    }
    const std::expected<std::size_t, Error> added =
        RetroSystemAdder::Add(m_editor.Stack(), *container, RetroSystemTableService::Table(), dialog->SelectedIds());
    if (!added)
    {
        Log::Error() << added.error();
        return;
    }
    const std::string text = std::format("Added {} {}", *added, *added == 1 ? "system" : "systems");
    Log::Info() << text;
    m_editor.ShowStatusMessage(text);
}

void RetroEditorExtensions::BuildMenu(std::string_view menuName, GDEMenuModel& model)
{
    (void)menuName;
    model.AddCommand(std::string(AddSystemsCommandId));
}

void RetroEditorExtensions::ExecuteCustomItem(std::string_view menuName, int tag)
{
    (void)menuName;
    (void)tag;
}

} // namespace RetroManager
