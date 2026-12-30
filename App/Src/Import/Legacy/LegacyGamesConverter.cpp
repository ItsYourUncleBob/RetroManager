#include "Import/Legacy/LegacyGamesConverter.h"

#include <format>
#include <unordered_map>

#include "GameLists/GameListValues.h"
#include "Import/ImportMediaResolver.h"
#include "Import/Legacy/LegacyTree.h"
#include "StringUtil.h"

namespace RetroManager
{

using namespace GenericData;

namespace
{

std::string Example(std::string_view systemId, std::string_view what)
{
    return std::format("{}: {}", systemId, what);
}

// Dates keep the text when the project's rule cannot read it.
std::string Date(const std::string& text)
{
    if (text.empty())
        return text;
    const std::string normalized = GameListValues::NormalizeDate(text);
    return normalized.empty() ? text : normalized;
}

} // namespace

std::string LegacyGamesConverter::RomKey(std::string_view romPath)
{
    std::string key(romPath);
    for (char& c : key)
    {
        if (c == '\\')
            c = '/';
    }
    while (key.starts_with("./"))
        key.erase(0, 2);
    return key;
}

std::string LegacyGamesConverter::MediaPath(std::string_view path)
{
    if (path.empty() || path.starts_with("./") || path.starts_with("../") || path.starts_with("/") || path.starts_with("\\") || path.starts_with(".\\"))
        return std::string(path);
    if (path.size() >= 2 && path[1] == ':')
        return std::string(path);
    return "./" + std::string(path);
}

const RetroSystemInfo* LegacyGamesConverter::FindSystem(const RetroSystemTable& table, std::string_view name)
{
    const std::string_view trimmed = StringUtil::Trim(name);
    if (const RetroSystemInfo* exact = table.Find(trimmed))
        return exact;
    return table.Find(StringUtil::ToLowerAscii(trimmed));
}

std::vector<LegacyMergedSystem> LegacyGamesConverter::Group(LegacyContext& context, LegacyBatoceraProject& project)
{
    std::vector<LegacyMergedSystem> merged;
    std::unordered_map<std::string, std::size_t> byId;
    for (LegacySystem& system : project.systems)
    {
        const RetroSystemInfo* info = FindSystem(context.table, system.name);
        if (info == nullptr)
        {
            context.report.Skipped("BatoceraSystem", "the system table has no such system", std::format("{} ({} games)", system.name, system.games.size()));
            if (!system.games.empty())
                context.report.Skipped("BatoceraGame", "its system is not in the system table", system.name, system.games.size());
            continue;
        }
        auto found = byId.find(info->id);
        if (found == byId.end())
        {
            found = byId.emplace(info->id, merged.size()).first;
            LegacyMergedSystem entry;
            entry.info = info;
            entry.isIncluded = system.isIncluded;
            entry.maxGamesToKeep = system.maxGamesToKeep;
            merged.push_back(std::move(entry));
        }
        else
        {
            context.report.NotCarried("BatoceraSystem",
                                      system.wasNested ? "found inside another system; merged into the system of the same name"
                                                       : "listed twice; the games of both are imported into one system",
                                      system.name);
        }
        LegacyMergedSystem& entry = merged[found->second];
        ++entry.objects;
        for (LegacyGame& game : system.games)
            entry.games.push_back(&game);
    }
    return merged;
}

void LegacyGamesConverter::ConvertSystem(LegacyContext& context, const LegacyMergedSystem& merged)
{
    LegacyReport& report = context.report;
    const std::string& id = merged.info->id;
    auto* system = LegacyTree::Make<RetroSystem>(*context.systems, id, id, report, "BatoceraSystem");
    if (system == nullptr)
    {
        report.Skipped("BatoceraGame", "its system could not be added", id, merged.games.size());
        return;
    }
    system->SetSystem(id);
    system->SetIsIncluded(merged.isIncluded);
    system->SetMaxGamesToKeep(merged.maxGamesToKeep);
    report.Converted("BatoceraSystem", merged.objects);

    LegacyContext::SystemState& state = context.systemStates[id];
    state.system = system;
    state.byPath.reserve(merged.games.size());
    state.games.reserve(merged.games.size());
    for (LegacyGame* old : merged.games)
    {
        ImportGameValues& v = old->values;
        if (v.name.empty())
            v.name = old->itemName;
        if (v.name.empty())
            v.name = v.romPath.empty() ? std::string("Game") : ImportMediaResolver::BaseName(v.romPath);
        v.releaseDate = Date(v.releaseDate);
        v.lastPlayed = Date(v.lastPlayed);
        for (std::size_t i = 0; i < ImportMediaKinds::Count; ++i)
        {
            v.media[i] = MediaPath(v.media[i]);
            if (old->mediaSourceIds[i] == 0)
                continue;
            const auto source = context.sourceIds.find(old->mediaSourceIds[i]);
            if (source != context.sourceIds.end())
                v.sourceForMedia[i] = source->second;
            else
                report.NotCarried("BatoceraGame.SourceImageFor" + ImportMediaKinds::PathProperty(i), "the source is not in the project", Example(id, v.name));
        }
        if (old->romSourceId != 0)
        {
            const auto source = context.sourceIds.find(old->romSourceId);
            if (source != context.sourceIds.end())
                v.sourceForRom = source->second;
            else
                report.NotCarried("BatoceraGame.SourceImageForRom", "the source is not in the project", Example(id, v.name));
        }

        std::unique_ptr<RetroGame> game = GDRegistry::Instance().Create<RetroGame>(CreateMode::New);
        v.ApplyTo(*game);
        game->SetIsIncluded(old->isIncluded);
        game->SetMakeFavorite(old->makeFavorite);
        game->SetMakeKidGame(old->makeKidGame);
        game->SetOurRanking(old->ourRanking);
        RetroGame* raw = game.get();
        const std::expected<GDItem*, Error> added = system->AddChild(std::move(game));
        if (!added)
        {
            report.Skipped("BatoceraGame", "the new project does not accept it", Example(id, v.name));
            continue;
        }
        report.Converted("BatoceraGame");
        state.games.push_back(raw);
        if (!v.romPath.empty())
        {
            if (!state.byPath.emplace(RomKey(v.romPath), raw).second)
                report.NotCarried("BatoceraGame.RomPath", "another game of the system has the same ROM path; scraper games match the first", Example(id, v.romPath));
        }
    }
}

} // namespace RetroManager
