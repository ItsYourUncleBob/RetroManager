#pragma once

#include "GDDocument.h"
#include "GDObject.h"
#include "UniqueId.h"

namespace RetroManager
{

// Which mix level (and layer) a selected object of the project tree belongs to: the mix editor shows that level.
//   a MixImage                      the mix itself
//   a MixImageFallback              that fallback of its mix
//   a MixLayer, an image operation, or a source embedded in a layer   the level that contains the layer (at any depth), with the layer selected
//   a ScraperGameMixConfig          the mix it refers to
// Anything else (including a shared MixGameMediaSource under the mix sources) belongs to no mix.
struct MixEditTarget
{
    // The MixImage; null when the object belongs to none.
    GenericData::UniqueId mixId;
    // The level shown: the MixImage itself or one of its MixImageFallback.
    GenericData::UniqueId levelId;
    // The selected layer, or null.
    GenericData::UniqueId layerId;
    // The ScraperGameMixConfig that led here, or null.
    GenericData::UniqueId configId;

    [[nodiscard]] bool IsValid() const { return !mixId.IsNull(); }

    [[nodiscard]] static MixEditTarget Of(const GenericData::GDDocument& document, const GenericData::GDObject& object);
};

} // namespace RetroManager
