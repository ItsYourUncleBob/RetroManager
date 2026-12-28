#pragma once

#include <cstddef>
#include <filesystem>
#include <string>

#include "UniqueId.h"

namespace RetroManager
{

// What one cell of the Media panel says, made from a ResolvedSlots (MediaCellBuilder). Plain data with ids instead of pointers, so a cell is
// still safe to hold when the model changes: the action that uses it resolves the game again and finds the slot by `slotId`.
struct MediaCell
{
    enum class Kind
    {
        // A configured slot (or a mix source) of a game.
        GameSlot,
        // A slot of a system's own media.
        SystemSlot,
        // A scraped node of the game or the system that no slot owns.
        Orphan
    };

    Kind kind = Kind::GameSlot;
    // The index into ResolvedSlots::slots (GameSlot, SystemSlot) or ResolvedSlots::orphans (Orphan).
    std::size_t index = 0;
    // The slot's configuration id (null for an orphan).
    GenericData::UniqueId slotId;
    // The scraped node the cell shows: the slot's own node, the system image that fills it, or the orphan; null when there is none. This is what
    // selecting the cell selects in the editor.
    GenericData::UniqueId nodeId;
    // "Box", "Box > Clear Logo", "Box > Static Image"; for an orphan its type (and " (no slot)").
    std::string label;
    // "ScreenScraper (US)", "LaunchBox", "Local"; "Missing" when the cell has no image.
    std::string sourceText;
    // "Priority: High" for a missing configured slot (never for a mix source or an orphan); else empty.
    std::string priorityText;
    // The file of the image, absolute; empty when there is none.
    std::filesystem::path file;
    // The cell has an image.
    bool resolved = false;
    // The slot's own game node is locked (the person chose it).
    bool locked = false;
    // There is a game node of the slot that Lock / Unlock can change.
    bool lockable = false;
    // A mix source: it feeds a mix.
    bool isMix = false;

    [[nodiscard]] bool IsMissing() const { return !resolved; }
};

} // namespace RetroManager
