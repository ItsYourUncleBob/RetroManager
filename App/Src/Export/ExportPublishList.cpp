#include "Export/ExportPublishList.h"

#include <filesystem>
#include <format>
#include <map>
#include <set>

#include "Browser/ExportNames.h"
#include "Data/Games/RetroGame.h"
#include "Data/Games/RetroSystem.h"
#include "Data/Scraper/ScraperGameMediaConfig.h"
#include "Data/Scraper/ScraperGameMixConfig.h"
#include "Export/ExportPathRules.h"
#include "Data/Mix/MixImage.h"
#include "Data/Scraper/ScraperGame.h"
#include "Imaging/MediaName.h"
#include "Imaging/MixPlanBuilder.h"
#include "Imaging/MixTag.h"
#include "Path.h"
#include "Scraper/Media/ScrapedSlotResolver.h"

namespace RetroManager
{

namespace
{

constexpr std::size_t MaxProblemsPerSystem = 10;

class Filler
{
public:
    Filler(const RetroSystem& system, ExportSystemSnapshot& snapshot, ScrapedSlotResolver& resolver, MixPlanBuilder& plans, std::vector<ExportProblem>& problems)
        : m_system(system), m_snapshot(snapshot), m_resolver(resolver), m_plans(plans), m_problems(problems)
    {
    }

    void Run()
    {
        std::vector<const RetroGame*> games;
        for (const auto& child : m_system.Children())
        {
            const auto* game = dynamic_cast<const RetroGame*>(child.get());
            if (game != nullptr && game->IsIncluded())
                games.push_back(game);
        }
        if (games.empty() || games.size() != m_snapshot.games.size())
            return;
        std::set<std::string> mediaNames;
        for (std::size_t i = 0; i < games.size(); ++i)
        {
            ExportGameSnapshot& item = m_snapshot.games[i];
            const ResolvedSlots resolved = m_resolver.ResolveGame(*games[i], false);
            if (i == 0)
                ChooseSlots(resolved);
            for (const std::size_t index : m_slots)
                Add(item, resolved.slots[index], resolved);
            for (MixEntry& entry : m_mixes)
                AddMix(item, *games[i], entry);
            if (item.published.empty())
                continue;
            item.mediaName = MediaName::Of(item.values.romPath);
            if (!MediaName::IsUsable(item.mediaName))
            {
                Report(m_unusable, item, std::format("the ROM path '{}' gives no name that media files can have; its media are not published", item.values.romPath));
                item.mediaName.clear();
                item.published.clear();
                continue;
            }
            const std::string key = ExportPathRules::CaseKey(item.mediaName);
            const auto owner = m_owners.find(key);
            if (owner != m_owners.end())
            {
                Report(m_duplicates, item,
                       std::format("the media name '{}' is also that of '{}'; this game's media are not published", item.mediaName, owner->second));
                item.mediaName.clear();
                item.published.clear();
                continue;
            }
            m_owners.emplace(key, item.values.name);
        }
        for (const MixEntry& entry : m_mixes)
        {
            if (entry.noLayout != 0)
                AddProblem(ExportProblemKind::Note, std::format("{} game(s) have no complete layout for {}; nothing is published for them", entry.noLayout, entry.name));
        }
        Flush(m_missing, "media file(s) that slots record are not on disk");
        Flush(m_unusable, "game(s) have no usable media name");
        Flush(m_duplicates, "game(s) share a media name with another game");
    }

private:
    struct Counter
    {
        ExportProblemKind kind = ExportProblemKind::Note;
        std::size_t count = 0;
    };

    // A mix configuration that publishes (its tag is the first claim); `noLayout` counts the games it has no complete layout for.
    struct MixEntry
    {
        const ScraperGameMixConfig* config = nullptr;
        const MixImage* mix = nullptr;
        std::string name;
        std::size_t noLayout = 0;
    };

    // The slots that publish, in order; a tag that a slot or a mix configuration already has is a problem and the later one is left out.
    void ChooseSlots(const ResolvedSlots& resolved)
    {
        std::map<std::string, std::string> tags;
        for (std::size_t i = 0; i < resolved.slots.size(); ++i)
        {
            const ResolvedSlot& slot = resolved.slots[i];
            const auto* config = dynamic_cast<const ScraperGameMediaConfig*>(slot.config);
            if (slot.isMix || config == nullptr || config->OutputTag().empty())
                continue;
            const std::string& tag = config->OutputTag();
            if (!ExportNames::IsSafe(tag))
            {
                AddProblem(ExportProblemKind::InvalidPath, std::format("the output tag '{}' of '{}' cannot be a folder name; the slot is not published", tag, slot.slotName));
                continue;
            }
            if (!Claim(tags, tag, slot.slotName))
                continue;
            m_slots.push_back(i);
        }
        for (const ScraperGameMixConfig* mix : m_resolver.MixConfigsOf(m_system))
        {
            if (mix->OutputTag().empty())
                continue; // feeds another mix: not published
            if (!ExportNames::IsSafe(mix->OutputTag()))
            {
                AddProblem(ExportProblemKind::InvalidPath,
                           std::format("the output tag '{}' of '{}' cannot be a folder name; the mix is not published", mix->OutputTag(), std::string(mix->Name())));
                continue;
            }
            if (!Claim(tags, mix->OutputTag(), std::string(mix->Name())))
                continue;
            const MixImage* image = m_plans.MixOf(*mix);
            if (image == nullptr)
            {
                AddProblem(ExportProblemKind::Note, std::format("the mix configuration '{}' has no Mix; nothing is published for it", std::string(mix->Name())));
                continue;
            }
            m_mixes.push_back({mix, image, std::string(mix->Name()), 0});
        }
    }

    // The picture of a mix for a game, as the Media tab's mix cell has it: the plan of the scraped game, or of the game alone when it was never
    // scraped. A game with no complete layout publishes nothing (and is counted).
    void AddMix(ExportGameSnapshot& item, const RetroGame& game, MixEntry& entry)
    {
        const ScraperGame* scraped = m_plans.Resolver().ScrapedGameOf(game);
        MixPlan plan = scraped != nullptr ? m_plans.Build(*entry.config, *scraped) : m_plans.Build(*entry.mix, &game);
        if (!plan.HasActiveLevel())
        {
            ++entry.noLayout;
            return;
        }
        ExportPublishedMedia media;
        media.tag = entry.config->OutputTag();
        media.slot = entry.name;
        media.kind = ExportOriginKind::Composed;
        media.identity = MixTag::Compute(plan);
        // Only the active level is kept: a copy for a worker, small, and exactly what the compositor draws (the tag was made from the whole plan).
        MixLevelPlan level = std::move(plan.levels[static_cast<std::size_t>(plan.activeLevel)]);
        plan.levels.clear();
        plan.levels.push_back(std::move(level));
        plan.activeLevel = 0;
        media.plan = std::make_shared<const MixPlan>(std::move(plan));
        item.published.push_back(std::move(media));
    }

    bool Claim(std::map<std::string, std::string>& tags, const std::string& tag, const std::string& name)
    {
        const auto [at, added] = tags.emplace(ExportPathRules::CaseKey(tag), name);
        if (added)
            return true;
        AddProblem(ExportProblemKind::DuplicateDestination,
                   std::format("'{}' and '{}' have the same output tag '{}'; '{}' (the first) publishes to it", at->second, name, tag, at->second));
        return false;
    }

    void Add(ExportGameSnapshot& item, const ResolvedSlot& slot, const ResolvedSlots& resolved)
    {
        if (!slot.resolved)
        {
            if (slot.via == ResolvedSlot::Via::OwnNode)
                Report(m_missing, item,
                       std::format("the file of '{}' ({}) is not on disk; the slot is not published", slot.slotName, slot.storageLocation));
            return;
        }
        ExportPublishedMedia media;
        media.tag = static_cast<const ScraperGameMediaConfig*>(slot.config)->OutputTag();
        media.slot = slot.slotName;
        media.file = GenericData::Path::ToNativeUtf8(slot.file);
        const std::filesystem::path normal = slot.file.lexically_normal();
        const std::filesystem::path relative = resolved.cacheRoot.empty() ? std::filesystem::path() : normal.lexically_relative(resolved.cacheRoot);
        if (!relative.empty() && *relative.begin() != "..")
        {
            media.kind = ExportOriginKind::CacheFile;
            media.identity = relative.generic_string();
        }
        else
        {
            media.kind = ExportOriginKind::PlaceFile;
            media.identity = normal.generic_string();
        }
        item.published.push_back(std::move(media));
    }

    void AddProblem(ExportProblemKind kind, std::string message, const std::string& game = {})
    {
        ExportProblem problem;
        problem.kind = kind;
        problem.system = m_snapshot.folderName;
        problem.game = game;
        problem.message = std::move(message);
        m_problems.push_back(std::move(problem));
    }

    void Report(Counter& counter, const ExportGameSnapshot& item, std::string message)
    {
        if (++counter.count <= MaxProblemsPerSystem)
            AddProblem(counter.kind, std::move(message), item.values.name);
    }

    void Flush(const Counter& counter, const char* what)
    {
        if (counter.count > MaxProblemsPerSystem)
            AddProblem(counter.kind, std::format("{} more: {}", counter.count - MaxProblemsPerSystem, what));
    }

    const RetroSystem& m_system;
    ExportSystemSnapshot& m_snapshot;
    ScrapedSlotResolver& m_resolver;
    MixPlanBuilder& m_plans;
    std::vector<ExportProblem>& m_problems;
    std::vector<std::size_t> m_slots;
    std::vector<MixEntry> m_mixes;
    std::map<std::string, std::string> m_owners;
    Counter m_missing{ExportProblemKind::MissingInSource};
    Counter m_unusable{ExportProblemKind::InvalidPath};
    Counter m_duplicates{ExportProblemKind::DuplicateDestination};
};

} // namespace

void ExportPublishList::Fill(const RetroSystem& system, ExportSystemSnapshot& snapshot, ScrapedSlotResolver& resolver, MixPlanBuilder& plans,
                             std::vector<ExportProblem>& problems)
{
    Filler(system, snapshot, resolver, plans, problems).Run();
}

} // namespace RetroManager
