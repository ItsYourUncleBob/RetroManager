#include "Views/RetroMixThumbnailLoader.h"

#include "GDPngEncoder.h"
#include "Imaging/MixCompositor.h"

namespace RetroManager
{

using namespace GenericData;

std::string RetroMixThumbnailLoader::KeyOf(const std::string& tag)
{
    return "mix:" + tag;
}

RetroMixThumbnailLoader::RetroMixThumbnailLoader(std::shared_ptr<const MixPlan> plan) : m_plan(std::move(plan)) {}

std::expected<std::vector<std::byte>, Error> RetroMixThumbnailLoader::LoadBytes(const std::string& key)
{
    (void)key;
    if (m_plan == nullptr)
        return std::unexpected(Error("The mix cell has no plan"));
    auto composed = MixCompositor::Compose(*m_plan);
    if (!composed)
        return std::unexpected(composed.error());
    return GDPngEncoder::Encode(*composed->image);
}

} // namespace RetroManager
