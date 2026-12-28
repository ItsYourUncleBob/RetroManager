#pragma once

#include <filesystem>
#include <memory>

#include "Application/GDEThumbnailLoader.h"
#include "Imaging/MixPlan.h"

namespace RetroManager
{

// Supplies the picture of a mix cell to the thumbnail cache, on a worker: the generated file when it is current, else the composite of the plan (the
// active level, a layer without a file is an error). It owns a copy of what it reads (a file name or a plan), so it may outlive the project.
class RetroMixThumbnailLoader : public GenericData::GDEThumbnailLoader
{
public:
    // The key the cache uses for a picture: it names the staleness tag, so a changed picture is a new key.
    [[nodiscard]] static std::string KeyOf(const std::string& tag);

    // Loads `file` (a PNG).
    explicit RetroMixThumbnailLoader(std::filesystem::path file);
    // Composes the plan.
    explicit RetroMixThumbnailLoader(std::shared_ptr<const MixPlan> plan);

    std::expected<std::vector<std::byte>, GenericData::Error> LoadBytes(const std::string& key) override;

private:
    std::filesystem::path m_file;
    std::shared_ptr<const MixPlan> m_plan;
};

} // namespace RetroManager
