#pragma once

#include "Data/RetroDataBase.h"

namespace RetroManager
{

// Common base of anything a MixLayer's MediaConfig can refer to: a scrapeable game media slot, a scrapeable system media slot
// or a static image (was RetroScraperMediaConfig). Never placed in the tree itself.
class ScraperMediaConfig : public GDItem
{
    GD_CLASS_ABSTRACT(ScraperMediaConfig, GDItem)

public:
    ScraperMediaConfig();
    ~ScraperMediaConfig() override;
};

} // namespace RetroManager
