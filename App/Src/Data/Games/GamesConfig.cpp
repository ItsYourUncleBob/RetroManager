#include "Data/Games/GamesConfig.h"

namespace RetroManager
{

GamesConfig::GamesConfig() = default;
GamesConfig::~GamesConfig() = default;

void GamesConfig::OnCreated()
{
    SetName("Games Config");
}

} // namespace RetroManager
