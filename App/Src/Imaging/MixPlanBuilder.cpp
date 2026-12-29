#include "Imaging/MixPlanBuilder.h"

#include <chrono>
#include <cmath>

#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Mix/ImageClip.h"
#include "Data/Mix/ImageResize.h"
#include "Data/Mix/ImageTransform.h"
#include "Data/Mix/MixGameMediaSource.h"
#include "Data/Mix/MixImage.h"
#include "Data/Mix/MixImageFallback.h"
#include "Data/Mix/MixLayer.h"
#include "Data/Mix/MixSystemMediaSource.h"
#include "Data/Mix/ScraperStaticImageConfig.h"
#include "Data/Scraper/GameMediaSourceConfig.h"
#include "Data/Scraper/ScraperGame.h"
#include "Data/Scraper/ScraperGameMixConfig.h"
#include "Data/Scraper/ScraperSystem.h"
#include "Data/Scraper/SystemMediaSourceConfig.h"
#include "Path.h"
#include "Scraper/Media/MediaKinds.h"

namespace RetroManager
{

using GenericData::GDItem;

struct MixPlanBuilder::Context
{
    const RetroGame* game = nullptr;
    const RetroSystem* system = nullptr;
    std::filesystem::path projectFolder;
};

namespace
{

// The first file identity that a staleness tag needs; false when the file cannot be asked about.
bool Identify(const std::filesystem::path& file, MixSourcePlan& source)
{
    std::error_code error;
    const std::uint64_t size = std::filesystem::file_size(file, error);
    if (error)
        return false;
    const auto time = std::filesystem::last_write_time(file, error);
    if (error)
        return false;
    source.fileSize = size;
    source.fileTime = static_cast<std::int64_t>(time.time_since_epoch().count());
    return true;
}

std::string SystemIdOf(const RetroSystem& system)
{
    return system.System().empty() ? std::string(system.Name()) : system.System();
}

MixLayoutValues ReadLayoutValues(const MixLayer& layer)
{
    MixLayoutValues v;
    if (const MixTransform* transform = layer.Transform())
    {
        v.posX = transform->Pos().x;
        v.posY = transform->Pos().y;
        v.anchorX = transform->Anchor().x;
        v.anchorY = transform->Anchor().y;
        v.originX = transform->Origin().x;
        v.originY = transform->Origin().y;
        v.rotation = transform->Rotation();
        v.scaleX = transform->Scale().x;
        v.scaleY = transform->Scale().y;
        v.sizeMode = transform->SizeMode();
        v.fitWidth = transform->FitSize().x;
        v.fitHeight = transform->FitSize().y;
    }
    if (const MixDisplay* display = layer.Display())
    {
        v.visible = display->Visible();
        v.opacity = display->Opacity();
        v.zIndex = display->ZIndex();
    }
    return v;
}

} // namespace

MixPlanBuilder::MixPlanBuilder(const GenericData::GDDocument& document, MediaFileCheck* files) : m_document(document), m_resolver(document, files) {}

void MixPlanBuilder::Refresh()
{
    m_resolver.Refresh();
}

MixLayoutValues MixPlanBuilder::LayoutOf(const MixLayer& layer)
{
    return ReadLayoutValues(layer);
}

const RetroGame* MixPlanBuilder::GameOf(const ScraperGame& scraped) const
{
    return dynamic_cast<const RetroGame*>(m_document.Find(scraped.GameRef().id));
}

const RetroSystem* MixPlanBuilder::SystemOf(const ScraperSystem& scraped) const
{
    return dynamic_cast<const RetroSystem*>(m_document.Find(scraped.SystemRef().id));
}

const MixImage* MixPlanBuilder::MixOf(const ScraperGameMixConfig& config) const
{
    return dynamic_cast<const MixImage*>(m_document.Find(config.MixRef().id));
}

std::filesystem::path MixPlanBuilder::ProjectFolder() const
{
    return m_document.Path().parent_path();
}

MixSourcePlan MixPlanBuilder::ResolveSource(const MixLayer& layer, const Context& context, MixPlan& plan, const std::string& levelName)
{
    MixSourcePlan source;
    const GDItem* config = nullptr;
    std::size_t embedded = 0;
    for (const auto& child : layer.Children())
        if (dynamic_cast<const MixGameMediaSource*>(child.get()) != nullptr || dynamic_cast<const MixSystemMediaSource*>(child.get()) != nullptr)
        {
            ++embedded;
            if (config == nullptr)
                config = child.get();
        }
    const std::string where = levelName + ", layer " + std::string(layer.Name());
    if (embedded > 1)
        plan.warnings.push_back(where + ": " + std::to_string(embedded) + " embedded sources; only the first is used");
    if (embedded > 0 && !layer.MediaConfigRef().id.IsNull())
        plan.warnings.push_back(where + ": has an embedded source and a MediaConfig reference; the embedded source wins");
    if (config == nullptr)
        config = dynamic_cast<const GDItem*>(m_document.Find(layer.MediaConfigRef().id));
    if (config == nullptr)
        return source;

    source.configId = config->Id();
    source.configName = std::string(config->Name());
    source.label = source.configName;

    if (const auto* game = dynamic_cast<const GameMediaSourceConfig*>(config))
    {
        source.kind = MixSourcePlan::Kind::GameMedia;
        if (context.game == nullptr)
        {
            source.reason = "no game";
            source.label += " (no game)";
            return source;
        }
        if (!MediaKinds::IsPicture(game->MediaType()))
        {
            // A video or a manual cannot be drawn: the mix says so instead of trying to read it as a picture.
            source.kind = MixSourcePlan::Kind::Unusable;
            source.reason = "a " + std::string(MediaKinds::KindName(MediaKinds::Of(game->MediaType()))) + " slot is not a picture and cannot be a layer of a mix";
            return source;
        }
        const ResolvedSlot slot = m_resolver.ResolveGameSource(*context.game, *game);
        if (slot.resolved && !slot.file.empty())
        {
            source.file = slot.file;
            source.exists = true;
        }
        else
            source.reason = slot.gameNode != nullptr ? "its image file is missing" : "no image scraped";
    }
    else if (const auto* system = dynamic_cast<const SystemMediaSourceConfig*>(config))
    {
        source.kind = MixSourcePlan::Kind::SystemMedia;
        if (context.system == nullptr)
        {
            source.reason = "no system";
            source.label += " (no system)";
            return source;
        }
        const ResolvedSlot slot = m_resolver.ResolveSystemSource(*context.system, *system);
        if (slot.resolved && !slot.file.empty())
        {
            source.file = slot.file;
            source.exists = true;
        }
        else
            source.reason = slot.systemNode != nullptr ? "its image file is missing" : "no image scraped";
    }
    else if (const auto* fixed = dynamic_cast<const ScraperStaticImageConfig*>(config))
    {
        source.kind = MixSourcePlan::Kind::StaticImage;
        std::filesystem::path file = GenericData::Path::FromUtf8(fixed->ImagePath());
        if (fixed->ImagePath().empty())
            source.reason = "no image file is set";
        else
        {
            if (file.is_relative() && !context.projectFolder.empty())
                file = context.projectFolder / file;
            std::error_code error;
            if (std::filesystem::is_regular_file(file, error))
            {
                source.file = file;
                source.exists = true;
            }
            else
                source.reason = "the image file does not exist";
        }
    }
    else
    {
        source.kind = MixSourcePlan::Kind::Unusable;
        source.reason = "a " + std::string(config->GdObjectClassName()) + " cannot be the source of a layer";
    }
    if (source.exists && !Identify(source.file, source))
    {
        source.exists = false;
        source.file.clear();
        source.reason = "its image file cannot be read";
    }
    return source;
}

MixLayerPlan MixPlanBuilder::BuildLayer(const MixLayer& layer, const Context& context, MixLevelPlan& level, MixPlan& plan)
{
    MixLayerPlan result;
    result.id = layer.Id();
    result.name = std::string(layer.Name());
    result.layout = ReadLayoutValues(layer);
    result.kind = layer.Kind();
    result.fill = layer.FillColor();
    result.filter = layer.TextureFilter();
    result.source = ResolveSource(layer, context, plan, level.name);
    bool hasNested = false;
    for (const auto& child : layer.Children())
    {
        if (const auto* nested = dynamic_cast<const MixLayer*>(child.get()))
        {
            hasNested = true;
            result.children.push_back(BuildLayer(*nested, context, level, plan));
        }
        else if (const auto* clip = dynamic_cast<const ImageClip*>(child.get()))
        {
            MixOperation op;
            op.kind = MixOperation::Kind::Clip;
            op.name = std::string(clip->Name());
            op.clipAnchor = clip->Anchor();
            op.clipWidth = clip->Size().x;
            op.clipHeight = clip->Size().y;
            result.operations.push_back(std::move(op));
        }
        else if (const auto* resize = dynamic_cast<const ImageResize*>(child.get()))
        {
            MixOperation op;
            op.kind = MixOperation::Kind::Resize;
            op.name = std::string(resize->Name());
            op.method = resize->Method();
            op.targetWidth = resize->TargetWidth();
            op.targetHeight = resize->TargetHeight();
            op.scaleWidth = resize->ScaleWidth();
            op.scaleHeight = resize->ScaleHeight();
            result.operations.push_back(std::move(op));
        }
        else if (const auto* transform = dynamic_cast<const ImageTransform*>(child.get()))
        {
            MixOperation op;
            op.kind = MixOperation::Kind::Transform;
            op.name = std::string(transform->Name());
            op.translateX = transform->Translation().x;
            op.translateY = transform->Translation().y;
            op.rotation = transform->Rotation();
            result.operations.push_back(std::move(op));
        }
    }
    if (result.kind == MixLayerKind::Media && result.source.kind == MixSourcePlan::Kind::None && !hasNested)
        plan.warnings.push_back(level.name + ", layer " + result.name + ": shows nothing (it has no source and no nested layers)");

    return result;
}

MixLevelPlan MixPlanBuilder::BuildLevelPlan(const MixCanvas& canvas, const Context& context, MixPlan& plan)
{
    MixLevelPlan level;
    level.id = canvas.Id();
    level.name = std::string(canvas.Name());
    level.canvasWidth = static_cast<int>(std::lround(canvas.CanvasPixelSize().x));
    level.canvasHeight = static_cast<int>(std::lround(canvas.CanvasPixelSize().y));
    for (const auto& child : canvas.Children())
        if (const auto* layer = dynamic_cast<const MixLayer*>(child.get()))
            level.layers.push_back(BuildLayer(*layer, context, level, plan));
    // The level rule: every visible layer that has a source needs its file; a hidden layer (and what is nested in it), a solid-colour layer and a
    // layer without a source never block.
    struct Walk
    {
        static void Visit(const MixLayerPlan& layer, std::vector<std::string>& missing)
        {
            if (!layer.layout.visible)
                return;
            if (layer.kind == MixLayerKind::Media && layer.source.kind != MixSourcePlan::Kind::None && !layer.source.exists)
                missing.push_back(layer.name + ": " + layer.source.label + " has no image (" + layer.source.reason + ")");
            for (const MixLayerPlan& child : layer.children)
                Visit(child, missing);
        }
    };
    for (const MixLayerPlan& layer : level.layers)
        Walk::Visit(layer, level.missing);
    if (level.canvasWidth < 1 || level.canvasHeight < 1)
    {
        plan.warnings.push_back(level.name + ": the canvas is smaller than 1 pixel");
        level.missing.push_back("the canvas is smaller than 1 pixel");
    }
    level.complete = level.missing.empty();
    return level;
}

MixPlan MixPlanBuilder::Start(const MixImage& mix, const RetroGame* game, const RetroSystem*& system, Context& context)
{
    if (system == nullptr && game != nullptr)
        system = dynamic_cast<const RetroSystem*>(game->Owner());
    context.game = game;
    context.system = system;
    context.projectFolder = ProjectFolder();
    MixPlan plan;
    plan.mixId = mix.Id();
    plan.mixName = std::string(mix.Name());
    if (game != nullptr)
    {
        plan.gameId = game->Id();
        plan.gameName = std::string(game->Name());
    }
    if (system != nullptr)
        plan.systemId = SystemIdOf(*system);
    return plan;
}

MixPlan MixPlanBuilder::Build(const MixImage& mix, const RetroGame* game, const RetroSystem* system)
{
    Context context;
    MixPlan plan = Start(mix, game, system, context);
    plan.levels.push_back(BuildLevelPlan(mix, context, plan));
    for (const auto& child : mix.Children())
        if (const auto* fallback = dynamic_cast<const MixImageFallback*>(child.get()))
            plan.levels.push_back(BuildLevelPlan(*fallback, context, plan));
    for (std::size_t i = 0; i < plan.levels.size(); ++i)
        if (plan.levels[i].complete)
        {
            plan.activeLevel = static_cast<int>(i);
            break;
        }
    return plan;
}

MixPlan MixPlanBuilder::BuildLevel(const MixImage& mix, const GenericData::UniqueId& levelId, const RetroGame* game, const RetroSystem* system)
{
    Context context;
    MixPlan plan = Start(mix, game, system, context);
    const MixCanvas* level = &mix;
    if (levelId != mix.Id())
        for (const auto& child : mix.Children())
            if (const auto* fallback = dynamic_cast<const MixImageFallback*>(child.get()); fallback != nullptr && fallback->Id() == levelId)
                level = fallback;
    plan.levels.push_back(BuildLevelPlan(*level, context, plan));
    if (plan.levels.front().complete)
        plan.activeLevel = 0;
    return plan;
}

MixPlan MixPlanBuilder::Build(const ScraperGameMixConfig& config, const ScraperGame& scraped)
{
    const RetroGame* game = GameOf(scraped);
    if (const MixImage* mix = MixOf(config))
        return Build(*mix, game, nullptr);
    MixPlan plan;
    plan.mixName = std::string(config.Name());
    if (game != nullptr)
    {
        plan.gameId = game->Id();
        plan.gameName = std::string(game->Name());
    }
    plan.warnings.push_back("The mix configuration " + std::string(config.Name()) + " has no Mix");
    return plan;
}

} // namespace RetroManager
