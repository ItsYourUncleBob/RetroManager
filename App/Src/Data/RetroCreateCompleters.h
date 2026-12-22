#pragma once

#include "Data/RetroDataBase.h"

namespace GenericData
{
class GDDocument;
class GDObject;
} // namespace RetroManager

namespace RetroManager
{

// Gives new containers their fixed parts: a RetroProject gets GamesData (GamesConfig, RetroSystems), ScraperData (ScraperConfig,
// ScrapedData, MixData with MixMediaSources) and Destinations. The library runs create completers for an item added under a
// parent, so GamesData, ScraperData and MixData are registered here; a RetroProject is a root, for which no completer runs, so
// RetroProject::OnCreated calls AddFixedChildren itself. (A new MixLayer needs no completer: its Transform and Display are
// required components, which the registry adds.)
class RetroCreateCompleters
{
public:
    RetroCreateCompleters() = delete;

    // Adds the fixed children `item` should have, depending on its class, and does the same for the children it adds.
    static void AddFixedChildren(GDItem& item);

private:
    static void Complete(::GenericData::GDObject& created, ::GenericData::GDDocument& document, GDItem& parent);
    static bool Register();
    static GDItem* AddNew(GDItem& parent, const char* className);

    static inline const bool s_registered = Register();
};

} // namespace RetroManager
