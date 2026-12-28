#include "Imaging/MarqueeMixTemplate.h"

#include <exception>
#include <memory>

#include "Data/Mix/ImageClip.h"
#include "Data/Mix/ImageResize.h"
#include "Data/Mix/MixData.h"
#include "Data/Mix/MixGameMediaSource.h"
#include "Data/Mix/MixImage.h"
#include "Data/Mix/MixImageFallback.h"
#include "Data/Mix/MixLayer.h"
#include "Data/Mix/MixMediaSources.h"
#include "Data/Scraper/ScraperConfig.h"
#include "Data/Scraper/ScraperData.h"
#include "Data/Scraper/ScraperGameConfig.h"
#include "Data/Scraper/ScraperGameMediaFallback.h"
#include "Data/Scraper/ScraperGameMixConfig.h"
#include "Data/Scraper/ScraperSystemConfig.h"
#include "GDAddChildCommand.h"
#include "GDRegistry.h"
#include "GDTransaction.h"
#include "ReferenceTypeHandler.h"

namespace RetroManager
{

using namespace GenericData;

namespace
{

// A new object of a class, named.
template <class T>
std::unique_ptr<T> Make(const std::string& name)
{
    std::unique_ptr<T> created = GDRegistry::Instance().Create<T>(CreateMode::New);
    created->SetName(name);
    return created;
}

// The first child of `parent` of a class.
template <class T>
T* FirstChild(GDItem& parent)
{
    for (const auto& child : parent.Children())
        if (T* found = dynamic_cast<T*>(child.get()))
            return found;
    return nullptr;
}

bool HasChildNamed(const GDItem& parent, const std::string& name)
{
    for (const auto& child : parent.Children())
        if (child->Name() == name)
            return true;
    return false;
}

// "Marquee Source", else "Marquee Source 2", "Marquee Source 3"...
std::string FreeName(const GDItem& parent, const std::string& wanted)
{
    if (!HasChildNamed(parent, wanted))
        return wanted;
    for (int n = 2;; ++n)
    {
        const std::string candidate = wanted + " " + std::to_string(n);
        if (!HasChildNamed(parent, candidate))
            return candidate;
    }
}

void AddFallback(MixGameMediaSource& source, const std::string& name, GameImageMediaType type, ImageSource from)
{
    auto fallback = Make<ScraperGameMediaFallback>(name);
    fallback->SetMediaType(type);
    fallback->SetSource(from);
    (void)source.AddChild(std::move(fallback));
}

std::unique_ptr<MixGameMediaSource> MakeSource(const std::string& name, GameImageMediaType type, ImageSource from)
{
    auto source = Make<MixGameMediaSource>(name);
    source->SetMediaType(type);
    source->SetSource(from);
    return source;
}

std::unique_ptr<MixLayer> MakeMediaLayer(const std::string& name, const MixGameMediaSource& source)
{
    auto layer = Make<MixLayer>(name);
    layer->SetMediaConfigRef(ObjectRef{source.Id(), nullptr});
    return layer;
}

std::unique_ptr<MixLayer> MakeColourLayer(const std::string& name, Color colour, float opacity)
{
    auto layer = Make<MixLayer>(name);
    layer->SetKind(MixLayerKind::SolidColor);
    layer->SetFillColor(colour);
    layer->Transform()->SetSizeMode(SizeFitMode::Stretch);
    layer->Transform()->SetFitSize(Vector2{static_cast<float>(MarqueeMixTemplate::CanvasWidth), static_cast<float>(MarqueeMixTemplate::CanvasHeight)});
    layer->Display()->SetOpacity(opacity);
    return layer;
}

// The logo, centred on the canvas.
std::unique_ptr<MixLayer> MakeLogoLayer(const MixGameMediaSource& source)
{
    auto layer = MakeMediaLayer("Logo", source);
    layer->Transform()->SetSizeMode(SizeFitMode::FitWithin);
    layer->Transform()->SetFitSize(Vector2{1500.0f, 300.0f});
    layer->Transform()->SetAnchor(Vector2{0.5f, 0.5f});
    layer->Transform()->SetOrigin(Vector2{0.5f, 0.5f});
    return layer;
}

void SetCanvas(MixCanvas& canvas)
{
    canvas.SetCanvasPixelSize(Vector2{static_cast<float>(MarqueeMixTemplate::CanvasWidth), static_cast<float>(MarqueeMixTemplate::CanvasHeight)});
}

// Every ScraperGameConfig of the project, in configuration order, and the configurations that publish a tag.
void Collect(ScraperConfig& config, std::vector<ScraperGameConfig*>& gameConfigs)
{
    for (const auto& systemChild : config.Children())
        if (auto* systemConfig = dynamic_cast<ScraperSystemConfig*>(systemChild.get()))
            for (const auto& gameChild : systemConfig->Children())
                if (auto* gameConfig = dynamic_cast<ScraperGameConfig*>(gameChild.get()))
                    gameConfigs.push_back(gameConfig);
}

} // namespace

std::expected<MarqueeMixResult, Error> MarqueeMixTemplate::Add(GDDocument& document, GDCommandStack& stack)
{
    GDItem* root = document.Root();
    ScraperData* scraper = root != nullptr ? FirstChild<ScraperData>(*root) : nullptr;
    if (scraper == nullptr)
        return std::unexpected(Error("The project has no scraper data"));
    MixData* mixData = FirstChild<MixData>(*scraper);
    MixMediaSources* sources = mixData != nullptr ? FirstChild<MixMediaSources>(*mixData) : nullptr;
    if (mixData == nullptr || sources == nullptr)
        return std::unexpected(Error("The project has no Mixes node"));
    ScraperConfig* config = FirstChild<ScraperConfig>(*scraper);
    std::vector<ScraperGameConfig*> gameConfigs;
    if (config != nullptr)
        Collect(*config, gameConfigs);

    MarqueeMixResult result;

    // Is the tag published already?
    const ScraperGameMixConfig* publisher = nullptr;
    for (const ScraperGameConfig* gameConfig : gameConfigs)
        for (const auto& child : gameConfig->Children())
            if (const auto* mixConfig = dynamic_cast<const ScraperGameMixConfig*>(child.get()); mixConfig != nullptr && mixConfig->OutputTag() == OutputTag)
                publisher = publisher != nullptr ? publisher : mixConfig;

    // The sources.
    auto marquee = MakeSource(FreeName(*sources, "Marquee Source"), GameImageMediaType::Marquee, ImageSource::PixelcadeOnly);
    AddFallback(*marquee, "Scraped Marquee", GameImageMediaType::Marquee, ImageSource::Any);
    auto logo = MakeSource(FreeName(*sources, "Logo Source"), GameImageMediaType::ClearLogo, ImageSource::Any);
    AddFallback(*logo, "Carbon Wheel", GameImageMediaType::WheelCarbon, ImageSource::Any);
    AddFallback(*logo, "Steel Wheel", GameImageMediaType::WheelSteel, ImageSource::Any);
    auto fanArt = MakeSource(FreeName(*sources, "Fan Art Source"), GameImageMediaType::FanartBackground, ImageSource::Any);
    AddFallback(*fanArt, "Screenshot", GameImageMediaType::Screenshot, ImageSource::Any);

    // The mix.
    auto mix = Make<MixImage>(FreeName(*mixData, "Marquee Mix"));
    SetCanvas(*mix);
    {
        auto layer = MakeMediaLayer("Marquee", *marquee);
        layer->Transform()->SetSizeMode(SizeFitMode::Stretch);
        layer->Transform()->SetFitSize(Vector2{static_cast<float>(CanvasWidth), static_cast<float>(CanvasHeight)});
        (void)mix->AddChild(std::move(layer));
    }
    {
        auto fallback = Make<MixImageFallback>("Logo over fan art");
        SetCanvas(*fallback);
        auto background = MakeMediaLayer("Background", *fanArt);
        auto resize = Make<ImageResize>("Resize");
        resize->SetMethod(ResizeMethod::Uniform);
        resize->SetTargetWidth(CanvasWidth);
        (void)background->AddChild(std::move(resize));
        auto clip = Make<ImageClip>("Clip");
        clip->SetAnchor(ClipAnchor::Center);
        clip->SetSize(Vector2{static_cast<float>(CanvasWidth), static_cast<float>(CanvasHeight)});
        (void)background->AddChild(std::move(clip));
        (void)fallback->AddChild(std::move(background));
        (void)fallback->AddChild(MakeColourLayer("Shade", Color{0, 0, 0, 255}, 0.35f));
        (void)fallback->AddChild(MakeLogoLayer(*logo));
        (void)mix->AddChild(std::move(fallback));
    }
    {
        auto fallback = Make<MixImageFallback>("Logo over colour");
        SetCanvas(*fallback);
        (void)fallback->AddChild(MakeColourLayer("Background", Color{24, 24, 28, 255}, 1.0f));
        (void)fallback->AddChild(MakeLogoLayer(*logo));
        (void)mix->AddChild(std::move(fallback));
    }
    result.mixId = mix->Id();
    result.mixName = mix->Name();

    // The configuration.
    std::unique_ptr<ScraperGameMixConfig> mixConfig;
    ScraperGameConfig* target = gameConfigs.empty() ? nullptr : gameConfigs.front();
    if (publisher != nullptr)
        result.notes.push_back("The output tag \"" + std::string(OutputTag) + "\" is already published by " + std::string(publisher->Name()) +
                               ": no second configuration was added (two outputs for one file would clash). Point " + std::string(publisher->Name()) + " at " +
                               result.mixName + ", or change its tag.");
    else if (target == nullptr)
        result.notes.push_back("The project has no ScraperGameConfig, so no ScraperGameMixConfig was added: add one under a scraper configuration with the output tag \"" +
                               std::string(OutputTag) + "\" and " + result.mixName + " as its Mix.");
    else
    {
        mixConfig = Make<ScraperGameMixConfig>(FreeName(*target, "Marquee"));
        mixConfig->SetOutputTag(std::string(OutputTag));
        mixConfig->SetMixRef(ObjectRef{mix->Id(), nullptr});
        result.configId = mixConfig->Id();
        result.configName = mixConfig->Name();
        result.gameConfigName = std::string(target->Name());
        result.configAdded = true;
        if (gameConfigs.size() > 1)
            result.notes.push_back("The project has " + std::to_string(gameConfigs.size()) + " game configurations: " + result.configName + " went into the first, " +
                                   result.gameConfigName + ". Copy it to the others that should publish a marquee.");
    }

    try
    {
        GDTransaction transaction(stack, "Add Marquee Mix");
        for (std::unique_ptr<MixGameMediaSource>* source : {&marquee, &logo, &fanArt})
        {
            auto command = GDAddChildCommand::Create(*sources, std::move(*source));
            if (!command)
                return std::unexpected(command.error());
            transaction.Execute(std::move(*command));
        }
        auto mixCommand = GDAddChildCommand::Create(*mixData, std::move(mix));
        if (!mixCommand)
            return std::unexpected(mixCommand.error());
        transaction.Execute(std::move(*mixCommand));
        if (mixConfig != nullptr)
        {
            auto configCommand = GDAddChildCommand::Create(*target, std::move(mixConfig));
            if (!configCommand)
                return std::unexpected(configCommand.error());
            transaction.Execute(std::move(*configCommand));
        }
        transaction.Commit();
    }
    catch (const std::exception& exception)
    {
        return std::unexpected(Error(std::string("Adding the marquee mix failed: ") + exception.what()));
    }
    return result;
}

} // namespace RetroManager
