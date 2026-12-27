#include "Scraper/LaunchBox/LaunchBoxMediaTypes.h"

namespace RetroManager
{

std::vector<std::string_view> LaunchBoxMediaTypes::TypesFor(GameImageMediaType type)
{
    using T = GameImageMediaType;
    switch (type)
    {
        case T::Screenshot:
            return {"Screenshot - Gameplay"};
        case T::TitleScreen:
            return {"Screenshot - Game Title"};
        case T::GameSelectScreen:
            return {"Screenshot - Game Select"};
        case T::GameOverScreen:
            return {"Screenshot - Game Over"};
        case T::HighScoreScreen:
            return {"Screenshot - High Scores"};
        case T::BoxFront:
            return {"Box - Front", "Box - Front - Reconstructed"};
        case T::BoxBack:
            return {"Box - Back", "Box - Back - Reconstructed"};
        case T::BoxSpine:
            return {"Box - Spine"};
        case T::Box3D:
            return {"Box - 3D"};
        case T::CartFront:
            return {"Cart - Front"};
        case T::CartBack:
            return {"Cart - Back"};
        case T::Cart3D:
            return {"Cart - 3D"};
        case T::Disc:
            return {"Disc"};
        case T::ClearLogo:
            return {"Clear Logo"};
        case T::Marquee:
            return {"Arcade - Marquee"};
        case T::FanartBackground:
            return {"Fanart - Background"};
        case T::FanartBoxFront:
            return {"Fanart - Box - Front"};
        case T::FanartBoxBack:
            return {"Fanart - Box - Back"};
        case T::FanartCartFront:
            return {"Fanart - Cart - Front"};
        case T::FanartCartBack:
            return {"Fanart - Cart - Back"};
        case T::FanartDisc:
            return {"Fanart - Disc"};
        case T::FlyerFront:
            return {"Advertisement Flyer - Front"};
        case T::FlyerBack:
            return {"Advertisement Flyer - Back"};
        case T::ArcadeCabinet:
            return {"Arcade - Cabinet"};
        case T::ArcadeControlPanel:
            return {"Arcade - Control Panel"};
        case T::ArcadeControlsInfo:
            return {"Arcade - Controls Information"};
        case T::ArcadeCircuitBoard:
            return {"Arcade - Circuit Board"};
        case T::Banner:
            return {"Banner"};
        case T::Square:
            return {"Square"};
        case T::Poster:
            return {"Poster"};
        case T::Icon:
            return {"Icon"};
        default:
            return {};
    }
}

} // namespace RetroManager
