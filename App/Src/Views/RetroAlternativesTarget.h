#pragma once

#include "UniqueId.h"

namespace RetroManager
{

// What the Alternatives dialog is opened for. Ids, not pointers: the dialog finds the objects again whenever it needs them.
struct RetroAlternativesTarget
{
    enum class Kind
    {
        // A slot of a game (also a slot with no image yet).
        GameSlot,
        // A slot of a system's own media.
        SystemSlot,
        // A scraped node of a game that no slot owns (an orphan).
        GameNode
    };

    Kind kind = Kind::GameSlot;
    // The RetroGame (GameSlot, GameNode) or the RetroSystem (SystemSlot).
    GenericData::UniqueId ownerId;
    // The slot's configuration id (GameSlot, SystemSlot).
    GenericData::UniqueId slotId;
    // The ScraperGameMedia (GameNode).
    GenericData::UniqueId nodeId;
};

} // namespace RetroManager
