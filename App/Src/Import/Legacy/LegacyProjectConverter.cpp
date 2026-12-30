#include "Import/Legacy/LegacyProjectConverter.h"

#include <unordered_set>

#include "Data/Destinations/Destination.h"
#include "Data/Games/MetaDataMapEntry.h"
#include "Data/Games/RetroFolderSource.h"
#include "Data/Games/RetroImageSource.h"
#include "Data/Scraper/ScraperData.h"
#include "GDCreateCompleters.h"
#include "Import/Legacy/LegacyEnums.h"
#include "Import/Legacy/LegacyTree.h"
#include "Import/Legacy/LegacyValues.h"
#include "StringUtil.h"

namespace RetroManager
{

using namespace GenericData;

namespace
{

void CommonSourceProperties(RetroFilesSource& source, const LegacyObject& old)
{
    source.SetUseInImport(LegacyValues::Bool(old.Find("UseInImport"), true));
    source.SetUseForRoms(LegacyValues::Bool(old.Find("UseForRoms"), false));
    source.SetUseForMetaData(LegacyValues::Bool(old.Find("UseForMetaData"), false));
    // The old "share donor" is the new BIOS source (plan 5.2).
    source.SetUseForBios(LegacyValues::Bool(old.Find("UseForShare"), false));
    source.SetMediaSearchPattern(LegacyValues::Text(old.Find("MediaSearchPattern")));
    if (const std::optional<std::int64_t> mode = LegacyEnums::Parse("MetaDataListMode", old.Find("MetaDataMode")))
        source.SetMetaDataMode(static_cast<MetaDataListMode>(*mode));
}

std::string LowerPath(std::string_view path)
{
    std::string lower = StringUtil::ToLowerAscii(path);
    for (char& c : lower)
    {
        if (c == '\\')
            c = '/';
    }
    while (lower.size() > 1 && lower.back() == '/')
        lower.pop_back();
    return lower;
}

} // namespace

void LegacyProjectConverter::Create(LegacyContext& context, const std::string& name)
{
    context.document = std::make_unique<GDDocument>(name);
    context.project = GDRegistry::Instance().Create<RetroProject>(CreateMode::New);
    GDCreateCompleters::CompleteRoot(*context.project, *context.document);
    context.project->SetName(name);
    context.project->SetProjectName(name);
    GamesData* games = LegacyTree::FindChild<GamesData>(*context.project);
    ScraperData* scraper = LegacyTree::FindChild<ScraperData>(*context.project);
    context.destinations = LegacyTree::FindChild<Destinations>(*context.project);
    if (games == nullptr || scraper == nullptr || context.destinations == nullptr)
        throw std::logic_error("a new project has no fixed containers");
    context.gamesConfig = LegacyTree::FindChild<GamesConfig>(*games);
    context.systems = LegacyTree::FindChild<RetroSystems>(*games);
    context.scraperConfig = LegacyTree::FindChild<ScraperConfig>(*scraper);
    context.scrapedData = LegacyTree::FindChild<ScrapedData>(*scraper);
    context.mixData = LegacyTree::FindChild<MixData>(*scraper);
    context.mixSources = context.mixData != nullptr ? LegacyTree::FindChild<MixMediaSources>(*context.mixData) : nullptr;
    if (context.gamesConfig == nullptr || context.systems == nullptr || context.scraperConfig == nullptr || context.scrapedData == nullptr ||
        context.mixData == nullptr || context.mixSources == nullptr)
        throw std::logic_error("a new project has no fixed containers");
}

void LegacyProjectConverter::AddSources(LegacyContext& context, const std::vector<LegacyObject>& sources)
{
    for (const LegacyObject& old : sources)
    {
        RetroFilesSource* source = nullptr;
        if (old.type == "BatoceraImageRef")
        {
            auto* image = LegacyTree::Make<RetroImageSource>(*context.gamesConfig, old.name, "Disk image", context.report, old.type);
            if (image == nullptr)
                continue;
            image->SetFilename(LegacyValues::Text(old.Find("Filename")));
            source = image;
        }
        else
        {
            auto* folder = LegacyTree::Make<RetroFolderSource>(*context.gamesConfig, old.name, "Folder", context.report, old.type);
            if (folder == nullptr)
                continue;
            folder->SetFolderPath(LegacyValues::Text(old.Find("ShareFolder")));
            source = folder;
        }
        CommonSourceProperties(*source, old);
        if (old.id != 0)
            context.sourceIds[old.id] = source->Id();
        context.report.Converted(old.type);
        for (const LegacyObject& entry : old.children)
        {
            if (entry.type != "MetaDataMapEntry")
                continue;
            auto* map = LegacyTree::Make<MetaDataMapEntry>(*source, entry.name, "Tag", context.report, entry.type);
            if (map == nullptr)
                continue;
            map->SetSrcTag(LegacyValues::Text(entry.Find("SrcTag")));
            map->SetDstTag(LegacyValues::Text(entry.Find("DstTag")));
            context.report.Converted(entry.type);
        }
    }
}

std::string LegacyProjectConverter::DestinationRoot(const std::string& path, bool& isRoms)
{
    isRoms = false;
    std::string text(StringUtil::Trim(path));
    while (text.size() > 1 && (text.back() == '/' || text.back() == '\\'))
        text.pop_back();
    if (text.empty())
        return {};
    const std::size_t separator = text.find_last_of("/\\");
    if (separator == std::string::npos || !StringUtil::EqualsIgnoreCase(std::string_view(text).substr(separator + 1), "roms"))
        return text;
    isRoms = true;
    std::string parent = text.substr(0, separator);
    if (parent.empty() || parent.back() == ':')
        parent += '/';
    return parent;
}

void LegacyProjectConverter::AddDestinations(LegacyContext& context, const std::string& scraperOutput, const std::string& targetRoms)
{
    struct Candidate
    {
        const char* kind;
        const char* name;
        const std::string& path;
    };
    const Candidate candidates[] = {{"RetroScraperProject.OutputGameLocationRoot", "Legacy scraper output", scraperOutput},
                                    {"BatoceraProject.TargetRomsPath", "Legacy target roms", targetRoms}};
    std::unordered_set<std::string> seen;
    for (const Candidate& candidate : candidates)
    {
        const std::string trimmed(StringUtil::Trim(candidate.path));
        if (trimmed.empty())
            continue;
        if (LowerPath(trimmed).ends_with(".img"))
        {
            context.report.Skipped(candidate.kind, "it is a disk image; a destination is always a folder (D25)", trimmed);
            continue;
        }
        bool isRoms = false;
        const std::string root = DestinationRoot(trimmed, isRoms);
        if (!seen.insert(LowerPath(root)).second)
        {
            context.report.NotCarried(candidate.kind, "the same folder is already a destination", trimmed);
            continue;
        }
        auto* destination = LegacyTree::Make<Destination>(*context.destinations, candidate.name, "Destination", context.report, candidate.kind);
        if (destination == nullptr)
            continue;
        destination->SetKind(DestinationKind::LocalFolder);
        destination->SetRootPath(root);
        context.report.Converted(candidate.kind);
        if (!isRoms)
            context.report.Note(std::string("Check the destination '") + candidate.name + "': the old folder '" + trimmed +
                                "' is not named roms, so an export will create a roms folder in it");
    }
}

void LegacyProjectConverter::Folders(LegacyContext& context, const std::string& pixelcadeFolder, const std::string& scrapeCacheRoot, bool hasScraperProject)
{
    if (!pixelcadeFolder.empty())
    {
        context.scraperConfig->SetPixelcadeMarqueesPath(pixelcadeFolder);
        context.report.Converted("BatoceraProject.PixelcadeMarqueesSourcePath");
    }
    if (!scrapeCacheRoot.empty())
    {
        context.project->SetScrapeCacheRoot(scrapeCacheRoot);
        context.report.Converted("RetroScraperProject.ImageCacheRoot");
        context.report.Note("Check the scrape cache folder: it is '" + scrapeCacheRoot + "' as the old project named it, and may not exist on this machine");
    }
    else if (hasScraperProject)
        context.report.Note("The old scraper project names no scrape cache folder: set ScrapeCacheRoot of the project before scraping");
}

void LegacyProjectConverter::Finish(LegacyContext& context)
{
    for (const auto& [layer, oldId] : context.layerMediaRefs)
    {
        const auto found = context.configIds.find(oldId);
        if (found != context.configIds.end())
            layer->SetMediaConfigRef(ObjectRef{found->second, nullptr});
        else
            context.report.NotCarried("MixLayer.MediaConfig", "its media configuration is not in the new project", std::string(layer->Name()));
    }
    for (const auto& [config, oldId] : context.gameMixRefs)
    {
        const auto found = context.mixIds.find(oldId);
        if (found != context.mixIds.end())
            config->SetMixRef(ObjectRef{found->second, nullptr});
        else
            context.report.NotCarried("RetroScraperGameMixConfig.Mix", "its mix is not in the new project", std::string(config->Name()));
    }
    context.layerMediaRefs.clear();
    context.gameMixRefs.clear();
    if (const std::expected<void, Error> set = context.document->SetRoot(std::move(context.project)); !set)
        throw std::logic_error("the new project could not become the document's root: " + set.error().ToString());
}

} // namespace RetroManager
