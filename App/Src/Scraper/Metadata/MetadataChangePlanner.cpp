#include "Scraper/Metadata/MetadataChangePlanner.h"

#include <cmath>

namespace RetroManager
{

std::vector<MetadataField> MetadataChangePlanner::WantedFields(const MetadataGameState& state, bool scrapeNames)
{
    std::vector<MetadataField> wanted;
    for (const MetadataField field : MetadataFields::All())
    {
        if (field == MetadataField::Name && !scrapeNames)
            continue;
        if (!state.IsUser(field))
            wanted.push_back(field);
    }
    return wanted;
}

std::vector<MetadataFieldChange> MetadataChangePlanner::Plan(const MetadataGameState& state, const MetadataMerged& merged, bool scrapeNames)
{
    std::vector<MetadataFieldChange> changes;
    for (const MetadataField field : WantedFields(state, scrapeNames))
    {
        const std::optional<MetadataSourceKind> source = merged.Source(field);
        if (!source || !merged.text.Has(field))
            continue;
        MetadataFieldChange change;
        change.field = field;
        change.source = *source;
        if (field == MetadataField::Rating)
        {
            change.rating = *merged.text.rating;
            if (!(change.rating > 0.0f) || std::fabs(change.rating - state.rating) <= 0.0005f)
                continue;
        }
        else
        {
            change.text = *merged.text.Text(field);
            if (change.text.empty() || change.text == state.Text(field))
                continue;
        }
        changes.push_back(std::move(change));
    }
    return changes;
}

} // namespace RetroManager
