#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "Bios/MameMachine.h"

namespace RetroManager
{

// The reduced table of a MAME -listxml file: machine -> {romof, ROM-bearing devices, is a BIOS, has a disk}. The old tool kept the same
// four things in its mame_deps.tsv.
class MameDependencies
{
public:
    // Adds or replaces a machine (the name is made lower case).
    void Add(std::string name, MameMachine machine);
    // `next` (may be null) is asked for a machine this table does not know.
    [[nodiscard]] const MameMachine* Find(std::string_view name, const MameDependencies* next = nullptr) const;
    [[nodiscard]] std::size_t Count() const { return m_machines.size(); }
    [[nodiscard]] bool IsEmpty() const { return m_machines.empty(); }

    // The sets `machine` needs besides its own: the romof chain, and with `includeDevices` the ROM-bearing devices too and their own romof
    // chains and devices, recursively. Each name once, in the order found (a stack walk, as the old tool did); the machine itself is never in
    // it, a cycle ends where it closes, an unknown machine has no dependencies. Each step looks a machine up here first and then in `next`.
    [[nodiscard]] std::vector<std::string> Closure(std::string_view machine, bool includeDevices, const MameDependencies* next = nullptr) const;
    // True for a BIOS set that has a CHD (only those folders are copied).
    [[nodiscard]] bool BiosHasDisk(std::string_view set) const;

    // Said by the reader about what it read (a DAT has no device references).
    std::vector<std::string> notes;

private:
    std::unordered_map<std::string, MameMachine> m_machines;
};

} // namespace RetroManager
