#pragma once

#include <string>

namespace GenericData
{
class GDECommand;
class GDECommandRegistry;
} // namespace GenericData

namespace RetroManager
{

// Registration of the commands of the extensions. The registry outlives an installation of the extensions (they are installed again
// after Uninstall), so a command that exists is reused and bound again.
class RetroCommandRegistration
{
public:
    // The command with this id; registered with the label and description when it is not there yet.
    static GenericData::GDECommand* Obtain(GenericData::GDECommandRegistry& commands, const std::string& id, const std::string& label,
                                           const std::string& description);
};

} // namespace RetroManager
