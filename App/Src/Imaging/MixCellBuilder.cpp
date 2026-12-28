#include "Imaging/MixCellBuilder.h"

#include <set>

#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Mix/MixImage.h"
#include "Data/Scraper/ScraperGame.h"
#include "Data/Scraper/ScraperGameMixConfig.h"
#include "Imaging/MixPlanBuilder.h"
#include "Imaging/MixTag.h"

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

} // namespace

std::vector<MixCell> MixCellBuilder::Build(MixPlanBuilder& builder, const RetroGame& game)
{
    std::vector<MixCell> cells;
    const auto* system = dynamic_cast<const RetroSystem*>(game.Owner());
    if (system == nullptr)
        return cells;
    // A game that was never scraped has no ScraperGame: the plan is then built from the game alone, as the Mix tab does.
    const ScraperGame* scraped = builder.Resolver().ScrapedGameOf(game);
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
        MixPlan plan = scraped != nullptr ? builder.Build(*config, *scraped) : builder.Build(*mix, &game);
        cell.tag = MixTag::Compute(plan);
        if (!plan.HasActiveLevel())
        {
            cell.state = MixCellState::CannotBuild;
            cell.missingText = MissingLabels(plan);
            cell.whyNot = plan.WhyNoLevel();
        }
        else
        {
            cell.levelText = LevelText(plan);
            cell.state = cell.outputTag.empty() ? MixCellState::Feeds : MixCellState::Picture;
            cell.plan = std::make_shared<const MixPlan>(std::move(plan));
        }
        cells.push_back(std::move(cell));
    }
    return cells;
}

} // namespace RetroManager
