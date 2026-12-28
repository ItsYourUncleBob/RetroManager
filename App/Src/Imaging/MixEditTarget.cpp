#include "Imaging/MixEditTarget.h"

#include "Data/Mix/MixImage.h"
#include "Data/Mix/MixImageFallback.h"
#include "Data/Mix/MixLayer.h"
#include "Data/Scraper/ScraperGameMixConfig.h"

namespace RetroManager
{

using namespace GenericData;

MixEditTarget MixEditTarget::Of(const GDDocument& document, const GDObject& object)
{
    MixEditTarget target;
    for (const GDObject* node = &object; node != nullptr; node = node->Owner())
    {
        if (dynamic_cast<const MixLayer*>(node) != nullptr)
        {
            if (target.layerId.IsNull())
                target.layerId = node->Id();
        }
        else if (dynamic_cast<const MixImageFallback*>(node) != nullptr)
        {
            if (target.levelId.IsNull())
                target.levelId = node->Id();
        }
        else if (dynamic_cast<const MixImage*>(node) != nullptr)
        {
            target.mixId = node->Id();
            if (target.levelId.IsNull())
                target.levelId = node->Id();
            return target;
        }
        else if (const auto* config = dynamic_cast<const ScraperGameMixConfig*>(node))
        {
            const auto* mix = dynamic_cast<const MixImage*>(document.Find(config->MixRef().id));
            if (mix == nullptr)
                return {};
            target.configId = config->Id();
            target.mixId = mix->Id();
            target.levelId = mix->Id();
            target.layerId = UniqueId();
            return target;
        }
    }
    return {};
}

} // namespace RetroManager
