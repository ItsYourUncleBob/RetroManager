#include "Views/RetroCommandRegistration.h"

#include "Commands/GDECommand.h"
#include "Commands/GDECommandRegistry.h"

namespace RetroManager
{

using namespace GenericData;

GDECommand* RetroCommandRegistration::Obtain(GDECommandRegistry& commands, const std::string& id, const std::string& label,
                                             const std::string& description)
{
    GDECommand* command = commands.Find(id);
    if (command == nullptr)
    {
        command = commands.Register(id, label);
        command->SetDescription(description);
    }
    return command;
}

} // namespace RetroManager
