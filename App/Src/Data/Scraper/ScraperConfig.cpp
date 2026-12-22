#include "Data/Scraper/ScraperConfig.h"

namespace RetroManager
{

ScraperConfig::ScraperConfig() = default;
ScraperConfig::~ScraperConfig() = default;

void ScraperConfig::OnCreated()
{
    SetName("Scraper Config");
}

} // namespace RetroManager
