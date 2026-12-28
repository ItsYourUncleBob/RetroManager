#include "Imaging/MixGenerator.h"

#include <set>

#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Scraper/ScrapedData.h"
#include "Data/Scraper/ScraperGame.h"
#include "Data/Scraper/ScraperGameMixConfig.h"
#include "Data/Scraper/ScraperSystem.h"
#include "Imaging/MixOutputs.h"
#include "Imaging/MixTag.h"
#include "Scraper/Scrape/ScrapedNodes.h"

namespace RetroManager
{

using GenericData::Error;

namespace
{

std::string SystemIdOf(const RetroSystem& system)
{
    return system.System().empty() ? std::string(system.Name()) : system.System();
}

// The output of a configuration for a game; the text is why there is none.
std::expected<MixOutput, std::string> MakeOutput(const std::filesystem::path& projectFolder, const ScraperGameMixConfig& config, const RetroGame& game,
                                                 const std::string& systemId)
{
    MixOutput output;
    output.gameId = game.Id();
    output.mixConfigId = config.Id();
    output.systemId = systemId;
    output.gameName = std::string(game.Name());
    output.outputTag = config.OutputTag();
    output.romStem = MixOutputs::RomStem(game.RomPath());
    if (output.outputTag.empty())
        return std::unexpected("the output tag of " + std::string(config.Name()) + " is empty");
    if (!MixOutputs::IsUsableName(output.outputTag))
        return std::unexpected("the output tag \"" + output.outputTag + "\" cannot be a folder name");
    if (output.romStem.empty())
        return std::unexpected("the game has no ROM path");
    if (!MixOutputs::IsUsableName(output.romStem))
        return std::unexpected("the file name \"" + output.romStem + "\" cannot be used for a picture");
    output.key = MixOutputs::Key(output.outputTag, output.romStem);
    output.file = MixOutputs::OutputFile(projectFolder, systemId, output.outputTag, output.romStem);
    return output;
}

bool InScope(const MixGenerateScope& scope, const RetroSystem& system, const ScraperGame& scraped, const RetroGame& game)
{
    if (scope.kind == MixGenerateScope::Kind::Project)
        return true;
    for (const GenericData::UniqueId& id : scope.ids)
    {
        if (scope.kind == MixGenerateScope::Kind::Systems && id == system.Id())
            return true;
        if (scope.kind == MixGenerateScope::Kind::Games && (id == game.Id() || id == scraped.Id()))
            return true;
    }
    return false;
}

bool IsFile(const std::filesystem::path& file)
{
    std::error_code error;
    return std::filesystem::is_regular_file(file, error);
}

} // namespace

const MixIndex& MixIndexCache::Of(const std::filesystem::path& projectFolder, const std::string& systemId)
{
    const auto found = m_indexes.find(systemId);
    if (found != m_indexes.end())
        return found->second;
    return m_indexes.emplace(systemId, MixIndex::Load(MixOutputs::IndexFile(projectFolder, systemId))).first->second;
}

std::expected<MixGenerateSnapshot, Error> MixGenerator::BuildSnapshot(MixPlanBuilder& builder, const MixGenerateScope& scope, MixGenerateMode mode)
{
    MixGenerateSnapshot snapshot;
    snapshot.projectFolder = builder.ProjectFolder();
    snapshot.mode = mode;
    if (snapshot.projectFolder.empty())
        return std::unexpected(Error("The project has not been saved: the generated pictures are kept in a folder beside the project file"));
    const GenericData::GDItem* root = builder.Document().Root();
    const ScrapedData* scrapedData = root != nullptr ? ScrapedNodes::ScrapedDataOf(*root) : nullptr;
    if (scrapedData == nullptr)
        return snapshot;

    std::map<std::string, MixIndex> indexes;
    std::set<std::string> damaged;
    for (const auto& systemChild : scrapedData->Children())
    {
        const auto* scrapedSystem = dynamic_cast<const ScraperSystem*>(systemChild.get());
        const RetroSystem* system = scrapedSystem != nullptr ? builder.SystemOf(*scrapedSystem) : nullptr;
        if (system == nullptr)
            continue;
        const std::vector<const ScraperGameMixConfig*>& configs = builder.Resolver().MixConfigsOf(*system);
        if (configs.empty())
            continue;
        const std::string systemId = SystemIdOf(*system);
        std::map<std::string, std::string> keyOwners;
        for (const auto& gameChild : scrapedSystem->Children())
        {
            const auto* scraped = dynamic_cast<const ScraperGame*>(gameChild.get());
            const RetroGame* game = scraped != nullptr ? builder.GameOf(*scraped) : nullptr;
            if (game == nullptr || !InScope(scope, *system, *scraped, *game))
                continue;
            for (const ScraperGameMixConfig* config : configs)
            {
                MixGenerateItem item;
                auto made = MakeOutput(snapshot.projectFolder, *config, *game, systemId);
                if (!made)
                {
                    if (config->OutputTag().empty())
                        continue; // "Leave empty if this mix only feeds another mix": not an output
                    item.output.systemId = systemId;
                    item.output.gameName = std::string(game->Name());
                    item.output.outputTag = config->OutputTag();
                    item.reason = made.error();
                    snapshot.items.push_back(std::move(item));
                    continue;
                }
                item.output = std::move(*made);
                if (builder.MixOf(*config) == nullptr)
                {
                    item.reason = "the mix configuration " + std::string(config->Name()) + " has no Mix";
                    item.fileExists = IsFile(item.output.file);
                    item.action = MixGenerateAction::CannotBuild;
                    snapshot.items.push_back(std::move(item));
                    continue;
                }
                const auto owner = keyOwners.find(item.output.key);
                if (owner != keyOwners.end())
                {
                    item.reason = "the same picture file as " + owner->second;
                    snapshot.items.push_back(std::move(item));
                    continue;
                }
                keyOwners.emplace(item.output.key, item.output.gameName);

                auto indexIt = indexes.find(systemId);
                if (indexIt == indexes.end())
                {
                    std::string problem;
                    indexIt = indexes.emplace(systemId, MixIndex::Load(MixOutputs::IndexFile(snapshot.projectFolder, systemId), &problem)).first;
                    if (!problem.empty())
                        snapshot.notes.push_back(systemId + ": " + problem);
                }
                item.plan = builder.Build(*config, *scraped);
                item.tag = MixTag::Compute(item.plan);
                item.storedTag = indexIt->second.Tag(item.output.key);
                item.fileExists = IsFile(item.output.file);
                if (!item.plan.HasActiveLevel())
                {
                    item.reason = item.plan.WhyNoLevel();
                    item.action = item.fileExists ? MixGenerateAction::Remove : MixGenerateAction::CannotBuild;
                    item.plan = MixPlan{};
                }
                else if (mode == MixGenerateMode::All)
                {
                    item.action = MixGenerateAction::Generate;
                    item.reason = "regenerate all";
                }
                else if (!item.fileExists)
                {
                    item.action = MixGenerateAction::Generate;
                    item.reason = "file missing";
                }
                else if (mode == MixGenerateMode::Stale && item.storedTag != item.tag)
                {
                    item.action = MixGenerateAction::Generate;
                    item.reason = item.storedTag.empty() ? "not generated by this version" : "tag changed";
                }
                else
                {
                    item.action = MixGenerateAction::UpToDate;
                    item.plan = MixPlan{};
                }
                snapshot.items.push_back(std::move(item));
            }
        }
    }
    return snapshot;
}

MixGeneratedStatus MixGenerator::Query(MixPlanBuilder& builder, const ScraperGameMixConfig& config, const ScraperGame& scraped, MixIndexCache* indexes)
{
    MixGeneratedStatus status;
    const RetroGame* game = builder.GameOf(scraped);
    const auto* system = game != nullptr ? dynamic_cast<const RetroSystem*>(game->Owner()) : nullptr;
    if (game == nullptr || system == nullptr)
    {
        status.problem = "the scraped game has no game";
        return status;
    }
    const std::filesystem::path folder = builder.ProjectFolder();
    if (folder.empty())
    {
        status.problem = "the project has not been saved";
        return status;
    }
    auto made = MakeOutput(folder, config, *game, SystemIdOf(*system));
    if (!made)
    {
        status.problem = made.error();
        return status;
    }
    status.output = std::move(*made);
    status.fileExists = IsFile(status.output.file);
    const MixPlan plan = builder.Build(config, scraped);
    status.hasActiveLevel = plan.HasActiveLevel();
    status.tag = MixTag::Compute(plan);
    if (!status.hasActiveLevel)
        status.whyNoLevel = plan.WhyNoLevel();
    if (indexes != nullptr)
        status.storedTag = indexes->Of(folder, status.output.systemId).Tag(status.output.key);
    else
        status.storedTag = MixIndex::Load(MixOutputs::IndexFile(folder, status.output.systemId)).Tag(status.output.key);
    status.current = status.fileExists && status.hasActiveLevel && !status.tag.empty() && status.storedTag == status.tag;
    return status;
}

std::expected<MixComposeResult, Error> MixGenerator::ComposeNow(MixPlanBuilder& builder, const ScraperGameMixConfig& config, const ScraperGame& game,
                                                                const MixComposeOptions& options)
{
    const MixPlan plan = builder.Build(config, game);
    if (plan.levels.empty())
        return std::unexpected(Error(plan.warnings.empty() ? "The mix configuration has no Mix" : plan.warnings.front()));
    return MixCompositor::Compose(plan, options);
}

} // namespace RetroManager
