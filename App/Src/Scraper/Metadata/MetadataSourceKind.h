#pragma once

namespace RetroManager
{

// The two places the text of a game comes from. In this order of the enum nothing is stored (the origins are stored by the MetadataOrigin names).
enum class MetadataSourceKind
{
    ScreenScraper,
    LaunchBox
};

} // namespace RetroManager
