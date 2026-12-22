#include "Data/Scraper/ScrapedData.h"

namespace RetroManager
{

ScrapedData::ScrapedData() = default;
ScrapedData::~ScrapedData() = default;

void ScrapedData::OnCreated()
{
    SetName("Scraped Data");
}

} // namespace RetroManager
