#pragma once

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "Bios/MameDependencies.h"

namespace RetroManager
{

// The arcade lists of a project and which of them speaks for a system. For fbneo and neogeo a set is looked up in FBNeo's list first and then in
// MAME's, at every step of the walk to parents; mame uses MAME's list only. Either list may be missing (null).
class ArcadeLists
{
public:
    std::shared_ptr<const MameDependencies> mame;
    std::shared_ptr<const MameDependencies> fbneo;

    // True for the systems FBNeo's list speaks for.
    [[nodiscard]] static bool UsesFbneo(std::string_view systemId);

    // True when there is a list to look the system's sets up in.
    [[nodiscard]] bool Has(std::string_view systemId) const { return First(systemId) != nullptr; }
    [[nodiscard]] const MameMachine* Find(std::string_view systemId, std::string_view set) const;
    // MameDependencies::Closure over the system's lists.
    [[nodiscard]] std::vector<std::string> Closure(std::string_view systemId, std::string_view set, bool includeDevices) const;
    [[nodiscard]] bool BiosHasDisk(std::string_view systemId, std::string_view set) const;

private:
    // The list asked first and the one asked when it does not know a set (null when there is none).
    [[nodiscard]] const MameDependencies* First(std::string_view systemId) const;
    [[nodiscard]] const MameDependencies* Second(std::string_view systemId) const;
};

} // namespace RetroManager
