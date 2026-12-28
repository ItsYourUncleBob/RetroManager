#include "Imaging/MixCellBuilder.h"

#include <set>

#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Mix/MixImage.h"
#include "Data/Scraper/ScraperGame.h"
#include "Data/Scraper/ScraperGameMixConfig.h"
#include "Imaging/MixGenerator.h"
#include "Imaging/MixPlanBuilder.h"
#include "Imaging/MixTag.h"
#include "Path.h"

namespace RetroManager
{

namespace
{

// "Logo: Clear Logo Source has no image" -> "Logo".
std::string LabelOf(const std::string& missing)
{
    const std::size_t colon = missing.find(':');
    return colon == std::string::npos ? missing : missing.substr(0, colon);
}

std::string MissingLabels(const MixPlan& plan)
{
    std::string text;
    if (plan.levels.empty())
        return text;
    std::set<std::string> seen;
    for (const std::string& entry : plan.levels.front().missing)
    {
        const std::string label = LabelOf(entry);
        if (!seen.insert(label).second)
            continue;
        text += (text.empty() ? "" : ", ") + label;
    }
    return text;
}

std::string LevelText(const MixPlan& plan)
{
    const MixLevelPlan* level = plan.Active();
    if (level == nullptr)
        return {};
    return plan.activeLevel == 0 ? level->name : "fallback: " + level->name;
}

std::string RelativeText(const std::filesystem::path& file, const std::filesystem::path& folder)
{
    std::error_code error;
    std::filesystem::path relative = std::filesystem::relative(file, folder, error);
    if (error || relative.empty())
        relative = file;
    return relative.generic_string();
}

} // namespace

std::vector<MixCell> MixCellBuilder::Build(MixPlanBuilder& builder, MixIndexCache& indexes, const RetroGame& game)
{
    std::vector<MixCell> cells;
    const auto* system = dynamic_cast<const RetroSystem*>(game.Owner());
    if (system == nullptr)
        return cells;
    const ScraperGame* scraped = builder.Resolver().ScrapedGameOf(game);
    const std::filesystem::path folder = builder.ProjectFolder();
    for (const ScraperGameMixConfig* config : builder.Resolver().MixConfigsOf(*system))
    {
        MixCell cell;
        cell.configId = config->Id();
        cell.gameId = game.Id();
        cell.configName = std::string(config->Name());
        cell.outputTag = config->OutputTag();
        const MixImage* mix = builder.MixOf(*config);
        if (mix == nullptr)
        {
            cell.mixName = "none";
            cell.state = MixCellState::CannotBuild;
            cell.problem = "the configuration has no Mix";
            cells.push_back(std::move(cell));
            continue;
        }
        cell.mixId = mix->Id();
        cell.mixName = std::string(mix->Name());
        const bool isOutput = !cell.outputTag.empty();
        MixPlan plan;
        if (scraped != nullptr && isOutput)
        {
            const MixGeneratedStatus status = MixGenerator::Query(builder, *config, *scraped, &indexes);
            cell.problem = status.problem;
            cell.tag = status.tag;
            if (!status.problem.empty() || status.output.file.empty())
            {
                // The output cannot exist; the picture can still be previewed when a layout is complete.
                plan = builder.Build(*config, *scraped);
                cell.tag = MixTag::Compute(plan);
            }
            else
            {
                cell.outputFile = status.output.file;
                cell.outputRelative = RelativeText(status.output.file, folder);
                plan = builder.Build(*config, *scraped);
                cell.tag = status.tag;
            }
            if (!plan.HasActiveLevel())
            {
                cell.state = MixCellState::CannotBuild;
                cell.missingText = MissingLabels(plan);
                cell.whyNot = plan.WhyNoLevel();
            }
            else if (!status.problem.empty())
            {
                cell.state = MixCellState::CannotBuild;
                cell.levelText = LevelText(plan);
            }
            else
            {
                cell.levelText = LevelText(plan);
                cell.fileCurrent = status.current;
                cell.state = status.current ? MixCellState::Generated : status.fileExists ? MixCellState::Stale : MixCellState::NotGenerated;
            }
        }
        else
        {
            plan = scraped != nullptr ? builder.Build(*config, *scraped) : builder.Build(*mix, &game);
            cell.tag = MixTag::Compute(plan);
            cell.notScraped = scraped == nullptr;
            if (!plan.HasActiveLevel())
            {
                cell.state = MixCellState::CannotBuild;
                cell.missingText = MissingLabels(plan);
                cell.whyNot = plan.WhyNoLevel();
            }
            else
            {
                cell.levelText = LevelText(plan);
                cell.state = isOutput ? MixCellState::NotGenerated : MixCellState::Feeds;
            }
        }
        if (plan.HasActiveLevel())
            cell.plan = std::make_shared<const MixPlan>(std::move(plan));
        cells.push_back(std::move(cell));
    }
    return cells;
}

} // namespace RetroManager
