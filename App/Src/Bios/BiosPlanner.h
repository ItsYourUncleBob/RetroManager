#pragma once

#include <atomic>

#include "Bios/BiosPlan.h"
#include "Export/ExportSnapshot.h"
#include "Import/ImportSourceSet.h"

namespace RetroManager
{

// The BIOS files of an export (decision D27: nothing is shipped, the lists come from the user's own material, read at run time). Reads only.
//
// Console BIOS. Every source marked UseForBios is asked for bios/readme.txt (BiosListReader); the lists are merged (the first source in the
// project's order that has a heading wins it). A heading is matched with a system of the export by the system's BiosListNames, else its
// DisplayName or id. For every exported system (included, with an included game) the files its heading lists are looked for, by the path as
// listed, in the UseForBios sources in order, and the first one that has the file is wanted at the same path below the destination's root.
// The MD5 values a list gives are not checked (the old tool did not either): files are found by name, and a Note says that the list had
// hashes. A listed file that no source has is no error (the list tells what can be used, not what is required): it is counted and a few are
// listed. A system with no heading in any list is one Note. No list at all is one warning.
//
// Arcade dependency sets. For a system whose table entry says UsesMameDeps (mame, fbneo, neogeo), every included game's ROM name is a MAME
// machine; MameDependencies::Closure gives the parent, BIOS and (for mame only) device sets it needs, and each is looked for in every source
// (the UseForBios ones first, then the ROM sources) as the old tool did: <target>/<set>.zip or .7z of the source's bios folder, then
// bios/<set>.zip or .7z, then a recursive index of the system's folder in the source (zip and 7z by name, folders by name; the media folders
// are not entered). They are written to bios/mame (system mame) or bios/fbneo (the others), as the old tool wrote them. The CHD folder of a
// BIOS set that has one is copied whole. Without MameListXmlPath, or when the file cannot be read, arcade games are exported without
// dependency sets and one warning says so.
class BiosPlanner
{
public:
    BiosPlanner() = delete;

    // `sources` is the set made from snapshot.sources. `cancel` may be null; a cancelled plan is what it had found.
    [[nodiscard]] static BiosPlan Plan(const ExportSnapshot& snapshot, const ImportSourceSet& sources, const std::atomic<bool>* cancel);

    // The most missing files or sets listed one by one (the rest are counted).
    static constexpr std::size_t MaxListedMissing = 10;
};

} // namespace RetroManager
