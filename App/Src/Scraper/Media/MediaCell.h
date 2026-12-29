#pragma once

#include <cstddef>
#include <filesystem>
#include <string>

#include "Scraper/Media/MediaKinds.h"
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
        Orphan,
        // A ScraperGameMixConfig of the game's system: the picture of a mix for this game. `index` is the index into the model's mix cells; the
        // slot id and the node id are the configuration's id (selecting the cell selects the configuration).
        Mix
    };

    Kind kind = Kind::GameSlot;
    // The index into ResolvedSlots::slots (GameSlot, SystemSlot), ResolvedSlots::orphans (Orphan) or the mix cells (Mix).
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
    // What the cell holds: the kind of its file (by the extension), or of the media type the slot asks for when the cell is missing. A Video or Document cell shows a kind\n    // icon, the extension and the size instead of a thumbnail, and its file is opened by the system's own program (RetroMediaPanel).
    MediaKind fileKind = MediaKind::Picture;
    // The cell has an image.
    bool resolved = false;
    // The slot's own game node is locked (the person chose it).
    bool locked = false;
    // There is a game node of the slot that Lock / Unlock can change.
    bool lockable = false;
    // A mix source: it feeds a mix.
    bool isMix = false;
    // False for a game slot whose image no longer fits the slot's configuration (ResolvedSlot::fitsConfig); the cell shows a mark.
    bool fitsConfig = true;
    // What the cell's tooltip says: that it does not match the configuration and why, and for a mix source what it is ("Clear Logo Source is a
    // MixGameMediaSource: an input of Marquee Mix."); empty when there is nothing to add to the label.
    std::string toolTip;

    [[nodiscard]] bool IsMissing() const { return !resolved; }
};

} // namespace RetroManager
