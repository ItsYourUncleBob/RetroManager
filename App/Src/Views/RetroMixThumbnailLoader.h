#pragma once

#include <memory>

#include "Application/GDEThumbnailLoader.h"
#include "Imaging/MixPlan.h"

namespace RetroManager
{

// Supplies the picture of a mix cell to the thumbnail cache, on a worker: the composite of the plan (the active level, a layer without a file is an
// error), encoded as a PNG. It owns a copy of the plan, so it may outlive the project. No file of a picture is ever read.
class RetroMixThumbnailLoader : public GenericData::GDEThumbnailLoader
{
public:
    // The key the cache uses for a picture: it names the staleness tag, so a changed picture is a new key.
    [[nodiscard]] static std::string KeyOf(const std::string& tag);

    // Composes the plan.
    explicit RetroMixThumbnailLoader(std::shared_ptr<const MixPlan> plan);

    std::expected<std::vector<std::byte>, GenericData::Error> LoadBytes(const std::string& key) override;

private:
    std::shared_ptr<const MixPlan> m_plan;
};

} // namespace RetroManager
