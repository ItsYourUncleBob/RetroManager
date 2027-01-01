#include "ImageTool/MergeSystemPlanner.h"

#include <algorithm>
#include <array>
#include <format>
#include <optional>
#include <unordered_map>
#include <unordered_set>

#include "GameLists/GameListReader.h"
#include "GameNames/TitleText.h"
#include "ImageTool/ExtractNames.h"
#include "ImageTool/JsonLine.h"
#include "ImageTool/MergeCollection.h"
#include "ImageTool/MergeHash.h"
#include "ImageTool/MergePlanFile.h"
#include "ImageTool/MergeScummVmId.h"
#include "ImageTool/MergeScummVmIndex.h"
#include "ImageTool/MergeTargets.h"
#include "ImageTool/MergeUnitBuilder.h"
#include "Import/GameFileClassifier.h"
#include "Import/ImportListRead.h"
#include "Import/ImportScanMerge.h"
#include "Import/PlaylistParser.h"
#include "Import/RomScanner.h"
#include "Sources/SharePath.h"
#include "StringUtil.h"

namespace RetroManager
{

using GenericData::Error;
using GenericData::StringUtil;

namespace
{

// One game of the image that may get a row.
struct Candidate
{
    // Below the system's folder, with '/'.
    std::string relative;
    std::string listName;
    bool listed = false;
    GameFileDecision decision;
};

// Order: relative path without regard to case, then as written.
struct ByRelative
{
    bool operator()(const Candidate& a, const Candidate& b) const
    {
        const std::string la = StringUtil::ToLowerAscii(a.relative);
        const std::string lb = StringUtil::ToLowerAscii(b.relative);
        return la != lb ? la < lb : a.relative < b.relative;
    }
};

// A row being decided.
struct Decision
{
    MergeAction action = MergeAction::Review;
    std::string reason;
    std::string matched;
};

// Containers whose content cannot be compared with a list without unpacking them.
bool IsPacked(const std::string& lower)
{
    static constexpr std::array<std::string_view, 22> Types = {".7z", ".chd", ".rvz", ".gcz", ".wbfs", ".wia", ".ciso", ".cso", ".zso", ".pbp", ".cbn",
                                                               ".ecm", ".gz", ".nsz", ".xcz", ".z3ds", ".zcci", ".zcxi", ".z3dsx", ".squashfs",
                                                               ".wsquashfs", ".wua"};
    for (const std::string_view type : Types)
    {
        if (lower.ends_with(type))
            return true;
    }
    return false;
}

std::string StemOf(std::string_view path)
{
    return RomScanner::DefaultNameOf(SharePath::FileName(path));
}

// "Game (USA) [!]" -> "Game".
std::string WithoutTags(const std::string& title)
{
    const std::string bare = TitleText::RemoveBrackets(title);
    std::string result;
    for (const char c : bare)
    {
        if (c != ' ' || (!result.empty() && result.back() != ' '))
            result += c;
    }
    while (result.ends_with(' '))
        result.pop_back();
    return result.empty() ? title : result;
}

class Planner
{
public:
    Planner(const FileSource& image, const FileSource& collection, const RetroSystemInfo& system, const MergeOfficialList& official,
            const ImageToolContext& context, ImageToolProgress& progress)
        : m_image(image), m_collection(collection), m_system(system), m_official(official), m_context(context), m_progress(progress),
          m_directory(image.SystemDirectory(system.id)),
          // Home computers and ScummVM go by the image's game list, the others by the official lists.
          m_byList(system.category == RetroSystemCategory::Computer || system.category == RetroSystemCategory::Engine)
    {
    }

    std::expected<MergeSystemResult, Error> Run()
    {
        std::expected<std::vector<Candidate>, Error> candidates = Candidates();
        if (!candidates)
            return std::unexpected(candidates.error());
        for (std::string& problem : m_have.Load(m_collection, m_system, m_official))
            m_result.warnings.push_back(std::move(problem));
        for (const Candidate& candidate : *candidates)
        {
            if (m_context.Cancelled())
                break;
            Decide(candidate);
            m_progress.FileDone();
        }
        m_result.cancelled = m_context.Cancelled();
        return std::move(m_result);
    }

private:
    // What the image holds, as the import reads a source that is not marked complete: its game list and a scan of the folder.
    std::expected<std::vector<Candidate>, Error> Candidates()
    {
        const std::expected<RomScanResult, Error> scan = RomScanner::Scan(m_image, m_system, {}, {}, m_context.cancel);
        if (!scan)
            return std::unexpected(scan.error());
        for (const std::string& warning : scan->warnings)
            m_result.warnings.push_back(warning);

        ImportListRead read;
        if (scan->hasGameList)
        {
            const std::expected<GameListResult, Error> list = GameListReader::Load(m_image, scan->gameListPath);
            if (!list)
                m_result.warnings.push_back(std::format("the image's game list cannot be read: {}", list.error().ToString()));
            else
            {
                read.hasGameList = true;
                std::unordered_set<std::string> seen;
                for (const GameListEntry& entry : list->list.games)
                {
                    const std::string key = ImportScanMerge::CoverKey(entry.romPath);
                    if (key.empty() || !seen.insert(key).second)
                        continue;
                    ImportEntry item;
                    item.entry = entry;
                    read.entries.push_back(std::move(item));
                }
            }
        }
        ImportScanMerge::AddUncovered(read, *scan);
        ImportScanMerge::MarkParts(read, scan->playlistLinks, false);

        std::vector<Candidate> candidates;
        for (const ImportEntry& item : read.entries)
        {
            Candidate candidate;
            candidate.listed = !item.fromScan;
            const std::string path = SharePath::Join(m_directory, ImportScanMerge::CoverKey(item.entry.romPath));
            if (!path.starts_with(m_directory + "/") || !m_image.Exists(path))
            {
                if (candidate.listed)
                    ++m_result.listedMissing;
                continue;
            }
            candidate.relative = path.substr(m_directory.size() + 1);
            // Such a name cannot be written into the plan, and so not be asked for.
            if (!StringUtil::IsValidUtf8(candidate.relative))
            {
                m_result.warnings.push_back(std::format("a name that is not UTF-8 is left out: {}", path));
                continue;
            }
            candidate.listName = candidate.listed ? item.entry.name : std::string();
            GameFileFacts facts;
            facts.listed = candidate.listed;
            facts.hasList = read.hasGameList;
            facts.hasDescription = !item.entry.description.empty();
            facts.namedByPlaylist = item.namedByPlaylist;
            facts.playlistListed = item.playlistListed;
            facts.daphneCompanion = item.daphneCompanion;
            facts.ownerListed = item.ownerListed;
            facts.nonGameFileType = facts.listed && GameFileClassifier::IsNonGameFileType(candidate.relative, m_system.extensions);
            candidate.decision = GameFileClassifier::Classify(facts);
            // A part is copied with the game it belongs to.
            if (candidate.decision.fileClass != GameFileClass::PartOfGame)
                candidates.push_back(std::move(candidate));
        }
        std::ranges::sort(candidates, ByRelative());
        return candidates;
    }

    // The content of a file of the image.
    std::optional<RomHashResult> Content(const std::string& path)
    {
        const std::expected<RomHashResult, Error> hash = MergeHash::Of(m_image, path, false, m_context.cancel, m_progress.BytesCounter());
        if (hash)
            return *hash;
        if (!m_context.Cancelled())
        {
            m_result.warnings.push_back(std::format("cannot hash '{}': {}", path, hash.error().ToString()));
            ++m_result.failures;
        }
        return std::nullopt;
    }

    // Every file of the game is in the collection at its place, with the same content. Large files are not compared.
    bool SameFiles(const MergeUnit& unit, const std::vector<std::string>& targets)
    {
        if (unit.files.empty() || !unit.missing.empty())
            return false;
        for (std::size_t i = 0; i < unit.files.size(); ++i)
        {
            if (unit.files[i].size > MergeSystemPlanner::LargeFile || m_collection.FileSize(targets[i]) != static_cast<std::int64_t>(unit.files[i].size))
                return false;
        }
        for (std::size_t i = 0; i < unit.files.size(); ++i)
        {
            const std::optional<RomHashResult> here = Content(unit.files[i].path);
            const std::expected<RomHashResult, Error> there = MergeHash::Of(m_collection, targets[i], false, m_context.cancel);
            if (!here || !there || here->hashes.md5 != there->hashes.md5)
                return false;
        }
        return true;
    }

    // The official title of the game by its name.
    const MergeOfficialTitle* NamedTitle(const MergeUnit& unit) const
    {
        if (const MergeOfficialTitle* title = m_official.FindName(StemOf(unit.root)))
            return title;
        if (!StringUtil::ToLowerAscii(unit.root).ends_with(".m3u") || unit.files.size() < 2)
            return nullptr;
        // A multi-disc game: each disc the playlist names is on the list.
        const MergeOfficialTitle* first = nullptr;
        const std::expected<std::vector<std::byte>, Error> bytes = m_image.ReadFile(unit.root);
        if (!bytes)
            return nullptr;
        for (const std::string& disc : PlaylistParser::ParseM3u({reinterpret_cast<const char*>(bytes->data()), bytes->size()}))
        {
            const MergeOfficialTitle* title = m_official.FindName(StemOf(disc));
            if (title == nullptr)
                return nullptr;
            if (first == nullptr)
                first = title;
        }
        return first;
    }

    // The rules of a row whose game the collection does not have.
    Decision ByRules(const Candidate& candidate, const MergeUnit& unit, const std::optional<RomHashResult>& content,
                     const MergeOfficialTitle* onContent, const MergeOfficialTitle* onName) const
    {
        if (m_byList)
        {
            if (candidate.listed)
                return {MergeAction::Add, "named by the image's game list", {}};
            return {MergeAction::Review, "not named by the image's game list", {}};
        }
        if (m_official.IsEmpty())
            return {MergeAction::Review, "no official list for this system", {}};
        const bool single = !unit.folder && unit.files.size() == 1;
        if (single && content && onContent != nullptr)
            return {MergeAction::Add, "content on the official list", onContent->name};
        if (onName == nullptr)
            return {MergeAction::Review, "not on the official list", {}};
        if (!single || IsPacked(StringUtil::ToLowerAscii(unit.root)) || onName->files > 1)
            return {MergeAction::Add, "name only: the content cannot be compared with the list", onName->name};
        return {MergeAction::Review, "the name is on the official list, the content is different", onName->name};
    }

    void Decide(const Candidate& candidate)
    {
        const std::string root = SharePath::Join(m_directory, candidate.relative);
        std::expected<MergeUnit, Error> built = MergeUnitBuilder::Build(m_image, m_directory, root);
        MergeUnit unit;
        unit.root = root;
        std::string problem;
        if (built)
            unit = std::move(*built);
        else
            problem = built.error().ToString();

        // The target: the place in the image, with names that are usable here.
        std::string target = "/roms/" + m_system.id;
        for (const std::string& part : SharePath::Split(candidate.relative))
            target += "/" + ExtractNames::Safe(part);
        const std::expected<std::vector<std::string>, Error> targets = MergeTargets::For(unit, target, m_system.id);
        // With more than one file, a changed name would break what names it.
        bool renamed = !targets;
        if (targets && (unit.folder || unit.files.size() > 1))
        {
            for (std::size_t i = 0; i < unit.files.size(); ++i)
                renamed = renamed || (*targets)[i].substr(("/roms/" + m_system.id).size()) != unit.files[i].path.substr(m_directory.size());
        }

        const std::string stem = StemOf(candidate.relative);
        const bool single = !unit.folder && unit.files.size() == 1;
        const std::optional<MergeScummVmId> scummVm = m_system.id == "scummvm" ? MergeScummVmId::Read(m_image, root) : std::nullopt;
        const std::string folderName = FolderName(root);
        // By name first; content may say better which title of the official lists it is.
        const MergeOfficialTitle* onName = !m_byList && !m_official.IsEmpty() ? NamedTitle(unit) : nullptr;
        std::optional<std::string> titleHit = TitleHit(candidate, stem, folderName, onName);
        const bool nameHit = m_collection.Exists(target);

        // The content of the start file, unless it is large and the title is there already.
        std::optional<RomHashResult> content;
        const bool large = !unit.folder && !unit.files.empty() && unit.files.front().size > MergeSystemPlanner::LargeFile;
        if (!unit.folder && !unit.files.empty() && !(large && (titleHit || nameHit)))
            content = Content(unit.root);
        // Whether that content says which game this is.
        const bool identifies = single && content && content->hashes.size > 0 && MergeHash::IdentifiesGame(unit.root, unit.files.front().size);
        if (m_context.Cancelled())
            return;

        const MergeOfficialTitle* onContent = nullptr;
        if (!m_byList && identifies)
            onContent = m_official.FindContent(content->hashes);
        // The title the row is, and for a translated copy the one it was made from.
        const MergeOfficialTitle* listed = onContent != nullptr ? onContent : onName;
        const MergeOfficialTitle* version = listed == nullptr && !m_byList ? m_official.FindOriginal(stem) : listed;
        if (!titleHit && listed != nullptr)
            titleHit = TitleHit(candidate, stem, folderName, listed);
        const std::optional<std::string> gameHit = version != nullptr ? m_have.FindGame(version->Game()) : std::nullopt;
        const std::optional<std::string> idHit = scummVm ? m_have.ScummVmIds().Find(*scummVm) : std::nullopt;

        std::string name = candidate.listName.empty() ? stem : candidate.listName;
        std::string official;
        if (listed != nullptr)
        {
            official = listed->name;
            name = WithoutTags(official);
        }

        Decision decision;
        std::optional<std::string> same;
        if (candidate.decision.fileClass == GameFileClass::NotAGame)
            decision = {MergeAction::NotAGame, std::string(GameFileClassifier::ReasonText(candidate.decision.reason)), {}};
        else
        {
            if (identifies && unit.missing.empty())
                same = m_have.FindContent(content->hashes.md5, content->hashes.crc32);
            if (!same && targets && SameFiles(unit, *targets))
                same = target;
            if (same)
                decision = {MergeAction::Present, "the collection has this content", *same};
            else if (idHit)
                decision = {MergeAction::PossibleDuplicate, "the collection has this ScummVM game", *idHit};
            else if (gameHit || titleHit || nameHit)
            {
                std::string reason = gameHit    ? "the collection has another version of this game"
                                     : titleHit ? "the collection has a game of this title"
                                                : "the collection has a file of this name";
                if (large)
                    reason += " (content over 64 MB not compared)";
                decision = {MergeAction::PossibleDuplicate, reason, gameHit ? *gameHit : titleHit ? *titleHit : target};
            }
            else if (!problem.empty())
                decision = {MergeAction::Review, problem, {}};
            else if (!unit.missing.empty())
                decision = {MergeAction::Review, std::format("a file it needs is missing in the image: {}", unit.missing.front()), {}};
            else if (unit.files.empty())
                decision = {MergeAction::Review, "the folder is empty", {}};
            else if (unit.noGameFolder)
                decision = {MergeAction::Review, "no game folder beside the start file", {}};
            else if (renamed)
                decision = {MergeAction::Review, "a file name is not usable on this computer", {}};
            else if (listed != nullptr && !listed->parent.empty())
                decision = {MergeAction::Review, "another version is preferred", listed->parent};
            else
                decision = ByRules(candidate, unit, content, onContent, onName);
        }

        if (decision.action == MergeAction::Add)
            AgainstEarlier(decision, root, target, identifies ? content->hashes.md5 : std::string(), version, scummVm, name, stem);

        MergePlanRow row;
        row.action = std::string(MergePlanFile::ActionText(decision.action));
        row.system = m_system.id;
        row.source = root;
        row.target = target;
        // Text from the image and the lists must not make the plan unreadable.
        row.name = JsonLine::CleanUtf8(name);
        row.size = std::to_string(unit.Bytes());
        if (content)
            row.hash = "md5:" + StringUtil::ToUpperAscii(content->hashes.md5);
        row.reason = JsonLine::CleanUtf8(decision.reason);
        row.matched = JsonLine::CleanUtf8(decision.matched.empty() ? official : decision.matched);
        ++m_result.counts[static_cast<std::size_t>(decision.action)];
        if (decision.action == MergeAction::Add)
            m_result.addBytes += unit.Bytes();
        if (!problem.empty())
            ++m_result.failures;
        m_result.rows.push_back(std::move(row));
    }

    // The folder of a ScummVM start file, which is often the game's title; else empty.
    std::string FolderName(const std::string& root) const
    {
        const std::string parent = SharePath::Parent(root);
        if (m_system.id != "scummvm" || !MergeScummVmId::IsStartFile(root) || parent == m_directory)
            return {};
        return SharePath::FileName(parent);
    }

    // A game of the collection with the title of the file, of the list's name or of the folder, or with `official`'s title or its
    // parent's.
    std::optional<std::string> TitleHit(const Candidate& candidate, const std::string& stem, const std::string& folderName,
                                        const MergeOfficialTitle* official) const
    {
        std::optional<std::string> hit = m_have.Titles().Find(stem, stem);
        if (!hit && !candidate.listName.empty())
            hit = m_have.Titles().Find(candidate.listName, stem);
        if (!hit && !folderName.empty())
            hit = m_have.Titles().Find(folderName, folderName);
        // The disc tags of an official title are its own, so that the discs of a game stay apart.
        if (!hit && official != nullptr)
            hit = m_have.Titles().Find(official->name, official->name);
        if (!hit && official != nullptr && !official->parent.empty())
            hit = m_have.Titles().Find(official->parent, official->parent);
        return hit;
    }

    // A row that would be added against those added before it. `md5` is empty when the content does not identify the game.
    void AgainstEarlier(Decision& decision, const std::string& root, const std::string& target, const std::string& md5,
                        const MergeOfficialTitle* version, const std::optional<MergeScummVmId>& scummVm, const std::string& name,
                        const std::string& stem)
    {
        const std::string game = version != nullptr ? StringUtil::ToLowerAscii(version->Game()) : std::string();
        const std::string folderName = FolderName(root);
        const std::optional<std::string> sameId = scummVm ? m_addedIds.Find(*scummVm) : std::nullopt;
        const std::string targetKey = StringUtil::ToLowerAscii(target);
        std::optional<std::string> earlier = m_added.Find(stem, stem);
        if (!earlier)
            earlier = m_added.Find(name, stem);
        if (!earlier && !folderName.empty())
            earlier = m_added.Find(folderName, folderName);
        if (m_targets.contains(targetKey))
            decision = {MergeAction::Review, "an earlier row has the same target", m_targets.at(targetKey)};
        else if (sameId)
            decision = {MergeAction::PossibleDuplicate, "an earlier row has this ScummVM game", *sameId};
        else if (!md5.empty() && m_addedContent.contains(md5))
            decision = {MergeAction::PossibleDuplicate, "an earlier row has the same content", m_addedContent.at(md5)};
        else if (!game.empty() && m_addedGames.contains(game))
            decision = {MergeAction::PossibleDuplicate, "an earlier row has another version of this game", m_addedGames.at(game)};
        else if (earlier)
            decision = {MergeAction::PossibleDuplicate, "an earlier row has a game of this title", *earlier};
        else
        {
            m_targets.emplace(targetKey, root);
            if (!md5.empty())
                m_addedContent.emplace(md5, root);
            if (!game.empty())
                m_addedGames.emplace(game, root);
            if (scummVm)
                m_addedIds.Add(*scummVm, root);
            if (!folderName.empty())
                m_added.Add(folderName, folderName, root);
            m_added.Add(stem, stem, root);
            if (name != stem)
                m_added.Add(name, stem, root);
        }
    }

    const FileSource& m_image;
    const FileSource& m_collection;
    const RetroSystemInfo& m_system;
    const MergeOfficialList& m_official;
    const ImageToolContext& m_context;
    ImageToolProgress& m_progress;
    std::string m_directory;
    bool m_byList;
    MergeCollection m_have;
    MergeSystemResult m_result;
    // What the rows that say add bring.
    MergeTitleIndex m_added;
    std::unordered_map<std::string, std::string> m_addedContent;
    std::unordered_map<std::string, std::string> m_addedGames;
    MergeScummVmIndex m_addedIds;
    std::unordered_map<std::string, std::string> m_targets;
};

} // namespace

std::expected<MergeSystemResult, Error> MergeSystemPlanner::Plan(const FileSource& image, const FileSource& collection, const RetroSystemInfo& system,
                                                                 const MergeOfficialList& official, const ImageToolContext& context,
                                                                 ImageToolProgress& progress)
{
    return Planner(image, collection, system, official, context, progress).Run();
}

} // namespace RetroManager
