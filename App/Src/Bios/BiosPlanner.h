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
// The MD5 values a list gives are not checked: files are found by name. The list has no required/optional marks and names regional and
// per-emulator alternatives, so a listed file that no source has is normal and is not reported. Per system with a heading that has files, the
// plan gets a count (found of listed, for the Output panel); only when none of them is found is there one MissingBios problem for the system.
// A system with no heading says nothing. No source marked for BIOS, or no list in them, is one Note (only when a system that is not an arcade one
// is exported).
//
// Arcade dependency sets. For a system whose table entry says UsesMameDeps (mame, fbneo, neogeo), every included game's ROM name is a MAME
// machine; MameDependencies::Closure gives the parent, BIOS and (for mame only) device sets it needs, and each is looked for in every source
// (the UseForBios ones first, then the ROM sources) as the old tool did: <target>/<set>.zip or .7z of the source's bios folder, then
// bios/<set>.zip or .7z, then a recursive index of the system's folder in the source (zip and 7z by name, folders by name; the media folders
// are not entered). They are written to bios/mame (system mame) or bios/fbneo (the others). The CHD folder of a BIOS set that has one is copied
// whole. A set no source has is one MissingBios problem (system, the first game that needs it, how many need it). For fbneo and neogeo a set is
// looked up in FBNeo's list (FbneoListPath) first and then in MAME's (ArcadeLists); a system with neither has no dependency sets. A list that is
// not set where it is needed, or cannot be read, is one BiosSetup problem. With FbneoListPath set, the sets of a system's games that no list
// knows are one Note per system.
class BiosPlanner
{
public:
    BiosPlanner() = delete;

    // `sources` is the set made from snapshot.sources. `cancel` may be null; a cancelled plan is what it had found.
    [[nodiscard]] static BiosPlan Plan(const ExportSnapshot& snapshot, const ImportSourceSet& sources, const std::atomic<bool>* cancel);
};

} // namespace RetroManager
