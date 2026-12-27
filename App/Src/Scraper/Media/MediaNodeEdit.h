#pragma once

#include <string>

#include "GDDocument.h"
#include "GDTransaction.h"
#include "Scraper/Cache/MediaRecord.h"
#include "UniqueId.h"

namespace RetroManager
{

class ScraperGame;
class ScraperGameMedia;
class ScraperSystem;
class ScraperSystemMedia;

// Writing a cache record into the project's scraped media nodes, through a GDTransaction (so that the caller makes one undo step of it). The
// shared part of the media selection and the local-media classes. Main thread. Only what differs is written: a node that already holds the record
// costs no command.
class MediaNodeEdit
{
public:
    MediaNodeEdit() = delete;

    // The record's media type, storage location, source, URL, CRC, region and size into the node, and Locked true when `lock`. True when
    // anything was written.
    static bool Apply(GenericData::GDTransaction& transaction, ScraperGameMedia& node, const MediaRecord& record, bool lock, std::string& problem);
    // The same for a system's node (it has no Locked).
    static bool Apply(GenericData::GDTransaction& transaction, ScraperSystemMedia& node, const MediaRecord& record, std::string& problem);
    // Sets the property of `target` to the value `scratch` holds for it (one command when it differs).
    static bool SetFrom(GenericData::GDTransaction& transaction, GenericData::GDObject& target, const GenericData::GDObject& scratch, const char* property,
                        std::string& problem);

    // A new node below the game (named after the record's media type), owned by the slot `slotId` (null: no owner), holding the record. Null with
    // the reason in `problem` when it cannot be added.
    static ScraperGameMedia* CreateGameNode(GenericData::GDDocument& document, GenericData::GDTransaction& transaction, ScraperGame& game,
                                            const MediaRecord& record, const GenericData::UniqueId& slotId, bool lock, std::string& problem);
    static ScraperSystemMedia* CreateSystemNode(GenericData::GDDocument& document, GenericData::GDTransaction& transaction, ScraperSystem& system,
                                                const MediaRecord& record, std::string& problem);
};

} // namespace RetroManager
