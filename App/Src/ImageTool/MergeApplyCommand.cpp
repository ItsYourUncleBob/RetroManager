#include "ImageTool/MergeApplyCommand.h"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstdio>
#include <format>
#include <ostream>
#include <system_error>
#include <unordered_map>

#include "GameLists/GameListEntryAppender.h"
#include "GameLists/GameListReplacer.h"
#include "Hashing/ChecksumListWriter.h"
#include "Hashing/RomHasher.h"
#include "ImageTool/ExtractDestination.h"
#include "ImageTool/FileExtractor.h"
#include "ImageTool/ImageToolLines.h"
#include "ImageTool/ImageToolProgress.h"
#include "ImageTool/MergeApplyGame.h"
#include "ImageTool/MergeHash.h"
#include "ImageTool/MergePlanFile.h"
#include "ImageTool/MergeTargets.h"
#include "ImageTool/MergeUnitBuilder.h"
#include "FileReadSource.h"
#include "Import/RomScanner.h"
#include "Path.h"
#include "Sources/ShareFolder.h"
#include "Sources/SharePath.h"
#include "StringUtil.h"
#include "Systems/EmbeddedSystemTable.h"

namespace RetroManager
{

using GenericData::Error;
using GenericData::StringUtil;

namespace
{

namespace fs = std::filesystem;

int Usage(ImageToolContext& context, std::string_view path, std::string_view message)
{
    ImageToolLines::WriteFailure(context.out, path, message);
    context.err << "RetroImageTool: " << path << ": " << message << '\n';
    return 2;
}

// A game list names these for the files they name; they get no checksums (as Write Missing Checksums).
bool NamesOtherFiles(const std::string& path)
{
    const std::string lower = StringUtil::ToLowerAscii(path);
    return lower.ends_with(".m3u") || lower.ends_with(".cue") || lower.ends_with(".gdi") || lower.ends_with(".scummvm") || lower.ends_with(".daphne");
}

class Apply
{
public:
    Apply(const ImageToolOptions& options, ImageToolContext& context, const DiskImage& image, const RetroSystemTable& table)
        : m_options(options), m_context(context), m_image(image), m_table(table), m_collection(GenericData::Path::FromUtf8(options.collection)),
          m_imageName(GenericData::Path::ToUtf8(image.ImagePath().filename())), m_start(std::chrono::steady_clock::now())
    {
    }
    Apply(const Apply&) = delete;
    Apply& operator=(const Apply&) = delete;

    ~Apply()
    {
        if (m_record != nullptr)
            std::fclose(m_record);
    }

    int Run(const std::vector<MergePlanRow>& rows)
    {
        std::vector<MergeApplyGame> games = Checked(rows);
        if (m_context.Cancelled())
            return Finish();
        if (!EnoughSpace(games))
            return Finish();
        if (!m_options.dryRun && !OpenRecord())
            return Finish();

        // The systems in the order of the plan.
        std::vector<std::string> systems;
        for (const MergeApplyGame& game : games)
        {
            if (std::ranges::find(systems, game.row.system) == systems.end())
                systems.push_back(game.row.system);
        }
        ImageToolProgress progress(m_context, 0, 0);
        for (const std::string& system : systems)
        {
            std::vector<GameListNewEntry> entries;
            for (MergeApplyGame& game : games)
            {
                if (game.row.system != system)
                    continue;
                if (m_context.Cancelled())
                    break;
                if (!Copy(game, progress))
                    continue;
                if (game.incomplete)
                    ReportRow(game.row, "not listed", "a file it needs is missing in the image; no game list entry is made");
                else if (const std::optional<GameListNewEntry> entry = EntryFor(game))
                    entries.push_back(*entry);
            }
            // What did arrive is listed, also after Ctrl+C.
            UpdateList(system, entries);
            if (m_context.Cancelled())
                break;
        }
        return Finish();
    }

private:
    // A line of standard output that is also kept in the record beside the plan.
    void Report(const JsonLine& line)
    {
        line.Write(m_context.out);
        if (m_record != nullptr)
        {
            const std::string text = line.ToText() + "\n";
            if (std::fwrite(text.data(), 1, text.size(), m_record) != text.size() || std::fflush(m_record) != 0)
            {
                ImageToolLines::WriteFailure(m_context.out, m_recordName, "cannot be written");
                ++m_failures;
                std::fclose(m_record);
                m_record = nullptr;
            }
        }
    }

    void ReportRow(const MergePlanRow& row, std::string_view status, std::string_view error)
    {
        JsonLine line;
        line.Add("image", m_imageName).Add("source", row.source).Add("target", row.target).Add("status", status).Add("error", error);
        Report(line);
    }

    void ReportFile(const MergeApplyFile& file, std::string_view status, std::string_view error = {})
    {
        JsonLine line;
        line.Add("image", m_imageName).Add("source", file.source).Add("target", file.target).Add("size", file.size).Add("status", status);
        if (!file.hashes.md5.empty())
            line.Add("crc32", file.hashes.crc32).Add("md5", file.hashes.md5).Add("sha1", file.hashes.sha1);
        if (!error.empty())
            line.Add("error", error);
        Report(line);
    }

    // Each row against the image and the collection, before anything is written.
    std::vector<MergeApplyGame> Checked(const std::vector<MergePlanRow>& rows)
    {
        std::vector<MergeApplyGame> games;
        std::unordered_map<std::string, std::string> targets;
        for (const MergePlanRow& row : rows)
        {
            const std::string action = StringUtil::ToLowerAscii(StringUtil::Trim(row.action));
            if (action != "add")
            {
                if (action != "present" && action != "possible duplicate" && action != "not a game" && action != "review" && action != "skip")
                {
                    JsonLine line;
                    line.Add("source", row.source).Add("warning", std::format("the action '{}' is not known; the row is left out", row.action));
                    line.Write(m_context.out);
                }
                continue;
            }
            if (m_context.Cancelled())
                break;
            MergeApplyGame game;
            game.row = row;
            if (const std::expected<void, Error> checked = CheckRow(game, targets); !checked)
                game.error = checked.error().ToString();
            if (m_context.Cancelled())
                break;
            games.push_back(std::move(game));
        }
        return games;
    }

    std::expected<void, Error> CheckRow(MergeApplyGame& game, std::unordered_map<std::string, std::string>& targets)
    {
        const MergePlanRow& row = game.row;
        if (m_table.Find(row.system) == nullptr)
            return std::unexpected(Error(std::format("'{}' is not a system id", row.system)));
        std::error_code code;
        const fs::path systemFolder = m_collection / "roms" / GenericData::Path::FromUtf8(row.system);
        if (!fs::is_directory(systemFolder, code))
            return std::unexpected(Error(std::format("the collection has no folder roms/{}", row.system)));
        if (!MergeTargets::IsSafe(row.target, row.system))
            return std::unexpected(Error(std::format("the target is not a safe path inside roms/{}", row.system)));
        const std::string source = SharePath::Clean(row.source);
        const std::vector<std::string> parts = SharePath::Split(source);
        if (parts.size() < 3 || parts.front() != "roms")
            return std::unexpected(Error("the source is not a file below /roms/<system>"));

        const std::expected<MergeUnit, Error> unit = MergeUnitBuilder::Build(m_image, "/roms/" + parts[1], source);
        if (!unit)
            return std::unexpected(unit.error());
        std::uint64_t size = 0;
        const std::string_view sizeText = StringUtil::Trim(row.size);
        const auto [end, ec] = std::from_chars(sizeText.data(), sizeText.data() + sizeText.size(), size);
        if (ec != std::errc() || end != sizeText.data() + sizeText.size() || size != unit->Bytes())
            return std::unexpected(Error(std::format("the size changed: the plan has '{}', the image has {} bytes", row.size, unit->Bytes())));
        if (!row.hash.empty())
        {
            const std::string_view hash = StringUtil::Trim(row.hash);
            if (!StringUtil::EqualsIgnoreCase(hash.substr(0, 4), "md5:") || unit->folder)
                return std::unexpected(Error("the hash of the row is not understood"));
            const std::expected<RomHashResult, Error> content = MergeHash::Of(m_image, source, false, m_context.cancel);
            if (!content)
                return std::unexpected(content.error());
            if (!StringUtil::EqualsIgnoreCase(content->hashes.md5, hash.substr(4)))
                return std::unexpected(Error("the content changed since the plan was made"));
        }
        const std::expected<std::vector<std::string>, Error> places = MergeTargets::For(*unit, row.target, row.system);
        if (!places)
            return std::unexpected(places.error());

        game.folder = unit->folder;
        game.incomplete = !unit->missing.empty() || unit->noGameFolder;
        for (std::size_t i = 0; i < unit->files.size(); ++i)
        {
            MergeApplyFile file;
            file.source = unit->files[i].path;
            file.target = (*places)[i];
            file.size = unit->files[i].size;
            file.local = MergeTargets::Local(m_collection, file.target);
            // A link or junction below the system's folder must not lead out of it.
            if (!MergeTargets::IsInside(file.local, systemFolder))
                return std::unexpected(Error(std::format("'{}' leads out of roms/{}", file.target, row.system)));
            const auto [claimed, isNew] = targets.emplace(StringUtil::ToLowerAscii(file.target), file.source);
            if (!isNew && claimed->second != file.source)
                return std::unexpected(Error(std::format("another row brings another file to '{}'", file.target)));
            if (std::expected<void, Error> looked = Look(file); !looked)
                return std::unexpected(looked.error());
            game.files.push_back(std::move(file));
        }
        return {};
    }

    // Whether the target is there, and with what.
    std::expected<void, Error> Look(MergeApplyFile& file)
    {
        const fs::path local = ExtractDestination::ForFileFunctions(file.local);
        std::error_code code;
        const fs::file_status status = fs::symlink_status(local, code);
        if (!fs::exists(status))
            return {};
        if (!fs::is_regular_file(status) || fs::file_size(local, code) != file.size || code)
        {
            file.conflict = true;
            return {};
        }
        const std::expected<RomHashResult, Error> here = MergeHash::Of(m_image, file.source, true, m_context.cancel);
        if (!here)
            return std::unexpected(here.error());
        const std::expected<GenericData::HashResult, Error> there = GenericData::BlockHasher::ComputeFile(local, m_context.cancel);
        if (!there)
            return std::unexpected(there.error());
        if (there->md5 == here->hashes.md5 && there->sha1 == here->hashes.sha1)
        {
            file.present = true;
            file.hashes = here->hashes;
        }
        else
            file.conflict = true;
        return {};
    }

    bool EnoughSpace(const std::vector<MergeApplyGame>& games)
    {
        std::unordered_map<std::string, std::uint64_t> wanted;
        for (const MergeApplyGame& game : games)
        {
            if (!game.error.empty() || game.HasConflict())
                continue;
            for (const MergeApplyFile& file : game.files)
            {
                if (!file.present)
                    wanted.emplace(StringUtil::ToLowerAscii(file.target), file.size);
            }
        }
        std::uint64_t needed = 0;
        for (const auto& [target, size] : wanted)
            needed += size;
        if (needed == 0)
            return true;
        std::error_code code;
        const fs::space_info space = fs::space(m_collection, code);
        // Room for the game lists and their backups too.
        constexpr std::uint64_t Spare = 16ull * 1024 * 1024;
        if (!code && space.available >= needed + Spare)
            return true;
        ImageToolLines::WriteFailure(m_context.out, m_options.collection,
                                     code ? std::format("the free space cannot be read: {}", code.message())
                                          : std::format("not enough free space: {} bytes are needed, {} are free", needed, space.available));
        ++m_failures;
        return false;
    }

    bool OpenRecord()
    {
        const std::string stamp = ChecksumListWriter::Stamp();
        for (int number = 1; number < 100; ++number)
        {
            const std::string suffix = number == 1 ? std::format(".applied-{}.jsonl", stamp) : std::format(".applied-{}-{}.jsonl", stamp, number);
            m_recordName = m_options.plan + suffix;
            const fs::path file = ExtractDestination::ForFileFunctions(GenericData::Path::FromUtf8(m_recordName));
            // "x": fails when the file is there.
            if (_wfopen_s(&m_record, file.c_str(), L"wbx") == 0 && m_record != nullptr)
                return true;
        }
        m_record = nullptr;
        ImageToolLines::WriteFailure(m_context.out, m_recordName, "cannot be created; nothing was copied");
        ++m_failures;
        return false;
    }

    // Copies the files of a game. True when all of them are there afterwards.
    bool Copy(MergeApplyGame& game, ImageToolProgress& progress)
    {
        if (!game.error.empty())
        {
            ++m_failures;
            ReportRow(game.row, "error", game.error);
            return false;
        }
        if (game.HasConflict())
        {
            // Nothing of a game with one file in the way is copied.
            ++m_conflicts;
            for (const MergeApplyFile& file : game.files)
                ReportFile(file, file.conflict ? "conflict" : "skipped",
                           file.conflict ? "the target is there with other content; not overwritten" : "another file of the game is a conflict");
            return false;
        }
        bool all = true;
        // The start file last, so that it never stands without the files it names.
        for (std::size_t i = game.files.size(); i-- > 0;)
        {
            MergeApplyFile& file = game.files[i];
            if (file.present)
            {
                ++m_present;
                ReportFile(file, "present");
                continue;
            }
            if (m_options.dryRun)
            {
                ++m_copied;
                m_bytes += file.size;
                ReportFile(file, "would copy");
                continue;
            }
            if (m_context.Cancelled() || !all)
                return false;
            const ExtractOutcome outcome =
                FileExtractor::Extract(m_image, file.source, file.local, m_image.ImagePath(), m_context.cancel, progress.BytesCounter());
            file.hashes = outcome.hashes;
            switch (outcome.status)
            {
            case ExtractStatus::Copied:
                ++m_copied;
                m_bytes += file.size;
                ReportFile(file, "copied");
                break;
            case ExtractStatus::Present:
                ++m_present;
                ReportFile(file, "present");
                break;
            case ExtractStatus::Cancelled:
                return false;
            case ExtractStatus::Conflict:
                ++m_conflicts;
                ReportFile(file, "conflict", outcome.error);
                all = false;
                break;
            case ExtractStatus::Error:
                ++m_failures;
                ReportFile(file, "error", outcome.error);
                all = false;
                break;
            }
            progress.FileDone();
        }
        return all;
    }

    std::optional<GameListNewEntry> EntryFor(const MergeApplyGame& game)
    {
        const MergePlanRow& row = game.row;
        const std::string prefix = std::format("/roms/{}/", row.system);
        GameListNewEntry entry;
        entry.path = "./" + row.target.substr(prefix.size());
        entry.name = StringUtil::IsValidUtf8(row.name) && !StringUtil::Trim(row.name).empty()
                         ? row.name
                         : RomScanner::DefaultNameOf(SharePath::FileName(row.target));
        if (game.folder || game.files.empty() || NamesOtherFiles(row.target))
            return entry;
        const MergeApplyFile& file = game.files.front();
        GenericData::HashResult hashes = file.hashes;
        // A one-file zip is listed with the checksums of the file in it.
        if (StringUtil::ToLowerAscii(row.target).ends_with(".zip"))
        {
            const std::expected<RomHashResult, Error> content = m_options.dryRun
                                                                    ? MergeHash::Of(m_image, file.source, false, m_context.cancel)
                                                                    : LocalContent(file);
            if (!content)
            {
                ++m_failures;
                ReportRow(row, "error", std::format("no list entry: cannot hash the copy: {}", content.error().ToString()));
                return std::nullopt;
            }
            hashes = content->hashes;
        }
        // Game lists hold upper-case hex.
        entry.crc32 = StringUtil::ToUpperAscii(hashes.crc32);
        entry.md5 = StringUtil::ToUpperAscii(hashes.md5);
        return entry;
    }

    static std::expected<RomHashResult, Error> LocalContent(const MergeApplyFile& file)
    {
        std::expected<std::unique_ptr<GenericData::FileReadSource>, Error> source =
            GenericData::FileReadSource::Open(ExtractDestination::ForFileFunctions(file.local));
        if (!source)
            return std::unexpected(source.error());
        return RomHasher::Hash(**source, SharePath::FileName(file.target));
    }

    void UpdateList(const std::string& system, const std::vector<GameListNewEntry>& entries)
    {
        if (entries.empty())
            return;
        const std::string name = std::format("/roms/{}/gamelist.xml", system);
        const fs::path list = MergeTargets::Local(m_collection, name);
        std::error_code code;
        const bool exists = fs::exists(fs::symlink_status(list, code));
        std::string bytes;
        if (exists)
        {
            const std::optional<std::string> read = GameListReplacer::ReadBytes(list);
            if (!read)
                return ListFailed(name, "cannot be read; it is left alone");
            bytes = *read;
        }
        const std::expected<std::vector<GameListNewEntry>, Error> missing = GameListEntryAppender::NotListed(bytes, entries);
        // An empty file is no list that could be added to.
        if (!missing || (exists && bytes.empty()))
            return ListFailed(name, missing ? "is empty; it is left alone" : "is left alone: " + missing.error().ToString());
        if (missing->empty())
            return;
        std::string text;
        if (exists)
        {
            const std::expected<std::string, Error> appended = GameListEntryAppender::Append(bytes, *missing);
            if (!appended)
                return ListFailed(name, "is left alone: " + appended.error().ToString());
            text = *appended;
        }
        else
            text = GameListEntryAppender::NewList(*missing);

        JsonLine line;
        line.Add("list", name).Add("entries", static_cast<std::uint64_t>(missing->size()));
        if (m_options.dryRun)
        {
            if (const std::expected<void, Error> clear = GameListReplacer::CheckClear(list); exists && !clear)
                return ListFailed(name, clear.error().ToString());
            line.Add("status", exists ? "would add" : "would create");
        }
        else if (exists)
        {
            const std::expected<std::string, Error> backup = GameListReplacer::Replace(list, bytes, text, ChecksumListWriter::Stamp());
            if (!backup)
                return ListFailed(name, backup.error().ToString());
            line.Add("status", "written").Add("backup", *backup);
        }
        else
        {
            if (const std::expected<void, Error> created = GameListReplacer::Create(list, text); !created)
                return ListFailed(name, created.error().ToString());
            line.Add("status", "created");
        }
        m_listed += missing->size();
        Report(line);
    }

    void ListFailed(const std::string& name, const std::string& message)
    {
        ++m_failures;
        JsonLine line;
        line.Add("list", name).Add("status", "error").Add("error", message);
        Report(line);
    }

    int Finish()
    {
        const bool cancelled = m_context.Cancelled();
        JsonLine counts;
        counts.Add("command", "merge-apply")
            .AddBool("dryRun", m_options.dryRun)
            .Add("copied", m_copied)
            .Add("present", m_present)
            .Add("conflicts", m_conflicts)
            .Add("failures", m_failures + m_conflicts)
            .Add("listEntries", m_listed)
            .Add("bytes", m_bytes)
            .AddBool("cancelled", cancelled)
            .AddSeconds("elapsedSeconds", std::chrono::duration<double>(std::chrono::steady_clock::now() - m_start).count());
        ImageToolLines::WriteSummary(m_context.out, counts);
        return m_failures + m_conflicts != 0 || cancelled ? 1 : 0;
    }

    const ImageToolOptions& m_options;
    ImageToolContext& m_context;
    const DiskImage& m_image;
    const RetroSystemTable& m_table;
    fs::path m_collection;
    std::string m_imageName;
    std::chrono::steady_clock::time_point m_start;
    std::FILE* m_record = nullptr;
    std::string m_recordName;
    std::uint64_t m_copied = 0;
    std::uint64_t m_present = 0;
    std::uint64_t m_conflicts = 0;
    std::uint64_t m_failures = 0;
    std::uint64_t m_listed = 0;
    std::uint64_t m_bytes = 0;
};

} // namespace

int MergeApplyCommand::Run(const ImageToolOptions& options, ImageToolContext& context, const DiskImage& image)
{
    const fs::path collection = GenericData::Path::FromUtf8(options.collection);
    const fs::path planFile = GenericData::Path::FromUtf8(options.plan);
    std::error_code code;
    if (!fs::is_directory(collection / "roms", code))
        return Usage(context, options.collection, "is not a collection folder (it has no folder 'roms')");
    // The record of what was done is written beside the plan.
    if (MergeTargets::IsInside(planFile, collection / "roms"))
        return Usage(context, options.plan, "the plan may not lie inside the collection's 'roms'");
    const std::expected<std::vector<MergePlanRow>, Error> rows = MergePlanFile::Read(planFile);
    if (!rows)
        return Usage(context, options.plan, rows.error().ToString());
    const std::expected<RetroSystemTable, Error> table = EmbeddedSystemTable::Load();
    if (!table)
        return Usage(context, "Systems.json", table.error().ToString());
    Apply apply(options, context, image, *table);
    return apply.Run(*rows);
}

} // namespace RetroManager
