#include "Scraper/LaunchBox/LaunchBoxRequest.h"

#include "Scraper/LaunchBox/LaunchBoxNameKey.h"

namespace RetroManager
{

LaunchBoxRequest LaunchBoxRequest::For(const RetroSystemInfo& system, std::string gameName, std::string_view romPath, GameImageMediaType mediaType,
                                       std::vector<RegionEnum> regionPriority)
{
    LaunchBoxRequest request;
    request.platformNames = system.launchBoxNames;
    request.isArcade = system.isArcade;
    request.gameName = std::move(gameName);
    request.romBaseName = LaunchBoxNameKey::RomBaseName(romPath);
    request.mediaType = mediaType;
    request.regionPriority = std::move(regionPriority);
    return request;
}

} // namespace RetroManager
