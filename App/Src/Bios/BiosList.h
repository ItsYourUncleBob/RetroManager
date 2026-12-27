#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "Bios/BiosListSystem.h"

namespace RetroManager
{

// The console BIOS list of a Batocera share (bios/readme.txt), or the merge of the lists of several sources.
struct BiosList
{
    // In the order they were read.
    std::vector<BiosListSystem> systems;
    // Lines the reader did not understand (kept as notes, not errors).
    std::vector<std::string> notes;

    [[nodiscard]] bool IsEmpty() const { return systems.empty(); }
    // The system with this heading (compared without regard to case and to white space around it), or null.
    [[nodiscard]] const BiosListSystem* Find(std::string_view heading) const;
    // Adds the systems of `other` whose headings this list does not have yet: the first list that has a heading wins it. Notes are appended.
    void MergeFrom(const BiosList& other);
    // How many files name at least one MD5 value.
    [[nodiscard]] std::size_t FilesWithHashes() const;
};

} // namespace RetroManager
