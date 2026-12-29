#pragma once

#include <array>
#include <optional>
#include <vector>

#include "Scraper/Metadata/MetadataField.h"
#include "Scraper/Metadata/MetadataSourceKind.h"
#include "Scraper/Metadata/MetadataText.h"

namespace RetroManager
{

// What the sources said about one game, put together field by field.
struct MetadataMerged
{
    MetadataText text;
    // The source each field was taken from (indexed by MetadataFields::Index); not set for a field no source had.
    std::array<std::optional<MetadataSourceKind>, MetadataFields::Count> from;

    [[nodiscard]] std::optional<MetadataSourceKind> Source(MetadataField field) const { return from[MetadataFields::Index(field)]; }
};

// The merge of the text of the sources, per field (pure: no model, no network). For each field the sources are tried in the order given and the first
// that has the field wins, so the second fills only what the first left empty; a source that is not in the order is never looked at. No instances.
class MetadataMerger
{
public:
    MetadataMerger() = delete;

    // `screenScraper` and `launchBox` may be null (the source was not asked, or had nothing).
    [[nodiscard]] static MetadataMerged Merge(const std::vector<MetadataSourceKind>& order, const MetadataText* screenScraper, const MetadataText* launchBox);
    // True when the sources after the first still have something to give for a field of `wanted`: the first source left one of them empty. Lets a run
    // skip the second source (a ScreenScraper request) when the first has filled everything that matters.
    [[nodiscard]] static bool NeedsNext(const MetadataText& first, const std::vector<MetadataField>& wanted);
};

} // namespace RetroManager
