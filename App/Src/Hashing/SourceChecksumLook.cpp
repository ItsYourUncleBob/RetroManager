#include "Hashing/SourceChecksumLook.h"

#include <algorithm>
#include <format>
#include <fstream>
#include <system_error>

#include "FileUtil.h"
#include "GameLists/GameListHashEditor.h"
#include "GameLists/GameListReader.h"
#include "Path.h"
#include "Sources/ShareFolder.h"
#include "Sources/SharePath.h"
#include "StringUtil.h"

namespace RetroManager
{

using GenericData::Error;
using GenericData::StringUtil;

namespace
{

constexpr std::string_view NameOnlyTypes[] = {".m3u", ".cue", ".gdi", ".scummvm", ".daphne"};

bool NamesOtherFiles(std::string_view path)
{
    const std::string lower = StringUtil::ToLowerAscii(path);
    for (const std::string_view type : NameOnlyTypes)
    {
        if (lower.ends_with(type))
            return true;
    }
    return false;
}

// Opening for update changes nothing and fails where the file cannot be written.
bool CanWrite(const std::filesystem::path& file)
{
    if (GenericData::FileUtil::IsReadOnly(file))
        return false;
    const std::fstream stream(file, std::ios::binary | std::ios::in | std::ios::out);
    return stream.is_open();
}

// Adds the entry to the files to hash, or returns why it is left out.
const char* Consider(const ShareFolder& folder, ChecksumSystem& system, std::set<std::string>& keys, std::size_t game, const GameListHashEntry& entry)
{
    const std::string& path = entry.romPath;
    if (path.empty())
        return "no path";
    const std::string directory = folder.SystemDirectory(system.folderName);
    if (path.front() == '/' || path.front() == '~' || path.find_first_of("\\:") != std::string::npos)
        return "outside the system folder";
    const std::string sharePath = SharePath::Join(directory, path);
    if (!sharePath.starts_with(directory + "/"))
        return "outside the system folder";
    if (NamesOtherFiles(sharePath))
        return "only names other files";
    const std::expected<FileEntry, Error> stat = folder.Stat(sharePath);
    if (!stat || stat->kind == FileKind::Missing)
        return "missing on disk";
    if (stat->kind == FileKind::Directory)
        return "a folder";
    if (stat->kind != FileKind::File)
        return "not a file";

    const std::string key = system.folderName + "/" + sharePath.substr(directory.size() + 1);
    system.wanted.push_back(ChecksumWanted{game, key, entry.needsCrc32, entry.needsMd5});
    if (keys.insert(key).second)
        system.requests.push_back(RomHashRequest{key, sharePath, stat->size, stat->modifiedTime});
    return nullptr;
}

void Report(ChecksumPlan& plan, const std::string& folderName, std::string message)
{
    plan.problems.push_back(ImportProblem{plan.source.name, folderName, std::move(message)});
}

} // namespace

std::string SourceChecksumLook::Refusal(const ImportSourceInfo& source)
{
    if (source.neverWriteIntoSource)
        return std::format("The source '{}' has NeverWriteIntoSource set. Switch NeverWriteIntoSource off on the source to write checksums into it.", source.name);
    if (source.isImage)
        return std::format("The source '{}' is a disk image. Checksums can only be written into a folder.", source.name);
    std::error_code code;
    if (source.configuredPath.empty() || !std::filesystem::is_directory(source.location, code))
        return std::format("The source '{}' cannot be written: its folder is not there.", source.name);
    return {};
}

std::set<std::string> SourceChecksumLook::ArcadeSystems(const RetroSystemTable& table)
{
    std::set<std::string> arcade;
    for (const RetroSystemInfo& system : table.Systems())
    {
        if (system.isArcade)
            arcade.insert(StringUtil::ToLowerAscii(system.id));
    }
    return arcade;
}

ChecksumPlan SourceChecksumLook::Look(const ImportSourceInfo& source, const std::set<std::string>& arcade, const GenericData::GDWorkerTask* task)
{
    ChecksumPlan plan;
    plan.source = source;
    plan.error = Refusal(source);
    if (!plan.error.empty())
        return plan;
    const auto opened = ShareFolder::Open(source.location);
    if (!opened)
    {
        plan.error = opened.error().ToString();
        return plan;
    }
    const ShareFolder& folder = **opened;
    const std::string root = SharePath::Clean(folder.SystemDirectory(""));
    const std::expected<std::vector<FileEntry>, Error> entries = folder.ListDirectory(root);
    if (!entries)
    {
        plan.error = entries.error().ToString();
        return plan;
    }
    std::size_t unwritable = 0;
    for (const FileEntry& directory : *entries)
    {
        if (task != nullptr && task->IsCancelled())
        {
            plan.cancelled = true;
            return plan;
        }
        if (directory.kind != FileKind::Directory || directory.name.starts_with('.'))
            continue;
        const std::string listPath = SharePath::Join(folder.SystemDirectory(directory.name), "gamelist.xml");
        if (!folder.IsFile(listPath))
            continue;
        const std::expected<std::vector<std::byte>, Error> bytes = folder.ReadFile(listPath, GameListReader::MaxFileBytes);
        if (!bytes)
        {
            Report(plan, directory.name, bytes.error().ToString());
            continue;
        }
        ChecksumSystem system;
        system.folderName = directory.name;
        system.listFile = folder.Root();
        for (const std::string& part : SharePath::Split(listPath))
            system.listFile /= GenericData::Path::FromUtf8(part);
        system.listBytes.assign(reinterpret_cast<const char*>(bytes->data()), bytes->size());
        const std::expected<std::vector<GameListHashEntry>, Error> games = GameListHashEditor::Read(system.listBytes);
        if (!games)
        {
            Report(plan, directory.name, "gamelist.xml is left alone: " + games.error().ToString());
            continue;
        }
        system.games = games->size();
        const bool isArcade = arcade.contains(StringUtil::ToLowerAscii(directory.name));
        std::set<std::string> keys;
        for (std::size_t i = 0; i < games->size(); ++i)
        {
            const GameListHashEntry& entry = (*games)[i];
            if (!entry.needsCrc32 && !entry.needsMd5)
                continue;
            ++system.missing;
            if (const char* reason = isArcade ? "arcade system" : Consider(folder, system, keys, i, entry))
                ++system.leftOut[reason];
        }
        if (!system.wanted.empty() && !CanWrite(system.listFile))
        {
            Report(plan, directory.name, "gamelist.xml cannot be written");
            ++unwritable;
            system.leftOut["list cannot be written"] += system.wanted.size();
            system.wanted.clear();
            system.requests.clear();
        }
        plan.systems.push_back(std::move(system));
    }
    plan.notWritable = unwritable != 0 && plan.ListsToWrite() == 0;
    return plan;
}

} // namespace RetroManager
