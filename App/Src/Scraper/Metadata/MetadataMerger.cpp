#include "Scraper/Metadata/MetadataMerger.h"

namespace RetroManager
{

MetadataMerged MetadataMerger::Merge(const std::vector<MetadataSourceKind>& order, const MetadataText* screenScraper, const MetadataText* launchBox)
{
    MetadataMerged merged;
    for (const MetadataField field : MetadataFields::All())
    {
        for (const MetadataSourceKind kind : order)
        {
            const MetadataText* text = kind == MetadataSourceKind::ScreenScraper ? screenScraper : launchBox;
            if (text != nullptr && text->Has(field))
            {
                merged.text.Take(*text, field);
                merged.from[MetadataFields::Index(field)] = kind;
                break;
            }
        }
    }
    return merged;
}

bool MetadataMerger::NeedsNext(const MetadataText& first, const std::vector<MetadataField>& wanted)
{
    for (const MetadataField field : wanted)
        if (!first.Has(field))
            return true;
    return false;
}

} // namespace RetroManager
