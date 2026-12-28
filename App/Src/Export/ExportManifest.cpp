#include "Export/ExportManifest.h"

#include <format>
#include <system_error>
#include <vector>

#include "Export/ExportPathRules.h"
#include "FileUtil.h"
#include "JsonParser.h"
#include "JsonValue.h"

namespace RetroManager
{

using GenericData::Error;
using GenericData::JsonValue;

namespace
{

constexpr std::string_view FormatName = "RetroManager.ExportManifest";

// How the manifest names an origin kind that is not a source file. A new kind is a new name; a reader that does not know one fails on the record.
std::string_view KindName(ExportOriginKind kind)
{
    switch (kind)
    {
    case ExportOriginKind::CacheFile:
        return "cache";
    case ExportOriginKind::Composed:
        return "mix";
    case ExportOriginKind::PlaceFile:
    case ExportOriginKind::Source:
        break;
    }
    return "file";
}

JsonValue ToJson(const ExportManifestFile& file)
{
    std::vector<JsonValue::Member> members;
    members.emplace_back("path", JsonValue::String(file.path));
    members.emplace_back("size", JsonValue::Number(static_cast<std::int64_t>(file.size)));
    members.emplace_back("time", JsonValue::Number(file.time));
    members.emplace_back("role", JsonValue::String(std::string(ExportFileRoles::Name(file.role))));
    if (!file.system.empty())
        members.emplace_back("system", JsonValue::String(file.system));
    if (!file.game.empty())
        members.emplace_back("game", JsonValue::String(file.game));
    if (file.origin.generated)
    {
        members.emplace_back("generated", JsonValue::Bool(true));
    }
    else
    {
        // A local file also writes the source fields (empty), so that an older reader still takes the record as a source file.
        members.emplace_back("source", JsonValue::String(file.origin.sourceName));
        members.emplace_back("sourceId", JsonValue::String(file.origin.sourceId));
        members.emplace_back("share", JsonValue::String(file.origin.sharePath));
        if (file.origin.kind != ExportOriginKind::Source)
        {
            members.emplace_back("originKind", JsonValue::String(std::string(KindName(file.origin.kind))));
            members.emplace_back("originPath", JsonValue::String(file.origin.identity));
        }
        members.emplace_back("sourceSize", JsonValue::Number(static_cast<std::int64_t>(file.origin.size)));
        members.emplace_back("sourceTime", JsonValue::Number(file.origin.time));
    }
    return JsonValue::Object(std::move(members));
}

std::string StringOr(const JsonValue& object, const char* key)
{
    const JsonValue* value = object.Find(key);
    return value != nullptr && value->IsString() ? std::string(value->AsString()) : std::string();
}

std::int64_t IntOr(const JsonValue& object, const char* key, bool& ok)
{
    const JsonValue* value = object.Find(key);
    const std::optional<std::int64_t> number = value != nullptr && value->IsNumber() ? value->ToInt64() : std::nullopt;
    if (!number)
    {
        ok = false;
        return 0;
    }
    return *number;
}

std::expected<ExportManifestFile, std::string> FromJson(const JsonValue& value)
{
    if (!value.IsObject())
        return std::unexpected("a file record is not an object");
    ExportManifestFile file;
    const std::string rawPath = StringOr(value, "path");
    const std::optional<std::string> path = ExportPathRules::CleanRelative(rawPath);
    if (!path || *path != rawPath)
        return std::unexpected(std::format("the path '{}' is not a clean relative path inside the destination", rawPath));
    file.path = *path;
    bool ok = true;
    const std::int64_t size = IntOr(value, "size", ok);
    file.time = IntOr(value, "time", ok);
    if (!ok || size < 0)
        return std::unexpected(std::format("the record of '{}' has no valid size and time", file.path));
    file.size = static_cast<std::uint64_t>(size);
    const std::optional<ExportFileRole> role = ExportFileRoles::FromName(StringOr(value, "role"));
    if (!role)
        return std::unexpected(std::format("the record of '{}' has an unknown role", file.path));
    file.role = *role;
    file.system = StringOr(value, "system");
    file.game = StringOr(value, "game");
    const JsonValue* generated = value.Find("generated");
    if (generated != nullptr && generated->IsBool() && generated->AsBool())
    {
        file.origin.generated = true;
    }
    else
    {
        const std::string kind = StringOr(value, "originKind");
        if (kind == "cache")
            file.origin.kind = ExportOriginKind::CacheFile;
        else if (kind == "file")
            file.origin.kind = ExportOriginKind::PlaceFile;
        else if (kind == "mix")
            file.origin.kind = ExportOriginKind::Composed;
        else if (!kind.empty())
            return std::unexpected(std::format("the record of '{}' has an unknown origin kind '{}'", file.path, kind));
        file.origin.identity = StringOr(value, "originPath");
        if (file.origin.kind != ExportOriginKind::Source && file.origin.identity.empty())
            return std::unexpected(std::format("the record of '{}' has no origin path", file.path));
        file.origin.sourceName = StringOr(value, "source");
        file.origin.sourceId = StringOr(value, "sourceId");
        file.origin.sharePath = StringOr(value, "share");
        bool originOk = true;
        const std::int64_t sourceSize = IntOr(value, "sourceSize", originOk);
        file.origin.time = IntOr(value, "sourceTime", originOk);
        if (!originOk || sourceSize < 0)
            return std::unexpected(std::format("the record of '{}' has no valid source size and time", file.path));
        file.origin.size = static_cast<std::uint64_t>(sourceSize);
    }
    return file;
}

} // namespace

std::filesystem::path ExportManifest::FileFor(const std::filesystem::path& root)
{
    return root / std::string(ExportPathRules::ManagedFolder) / "Manifest.json";
}

std::expected<ExportManifest, Error> ExportManifest::FromText(std::string_view text, const std::filesystem::path& fileForErrors)
{
    const std::expected<JsonValue, Error> json = GenericData::JsonParser::Parse(text, fileForErrors);
    if (!json)
        return std::unexpected(json.error());
    if (!json->IsObject())
        return std::unexpected(Error("the manifest is not a JSON object", fileForErrors));
    const JsonValue* format = json->Find("$format");
    if (format == nullptr || !format->IsString() || format->AsString() != FormatName)
        return std::unexpected(Error(std::format("not a {} file", FormatName), fileForErrors));
    const JsonValue* version = json->Find("$formatVersion");
    const std::optional<std::int64_t> number = version != nullptr && version->IsNumber() ? version->ToInt64() : std::nullopt;
    if (!number || *number < 1)
        return std::unexpected(Error("the manifest has no valid format version", fileForErrors));
    if (*number > FormatVersion)
    {
        return std::unexpected(Error(std::format("the manifest was written by a newer version of RetroManager (format {}; this one reads format {}); "
                                                 "nothing was exported",
                                                 *number, FormatVersion),
                                     fileForErrors));
    }
    const JsonValue* files = json->Find("files");
    if (files == nullptr || !files->IsArray())
        return std::unexpected(Error("the manifest has no 'files' list", fileForErrors));
    ExportManifest manifest;
    for (const JsonValue& item : files->Items())
    {
        std::expected<ExportManifestFile, std::string> file = FromJson(item);
        if (!file)
            return std::unexpected(Error("the manifest is damaged: " + file.error(), fileForErrors));
        std::string key = file->path;
        manifest.m_files.insert_or_assign(std::move(key), std::move(*file));
    }
    const JsonValue* pending = json->Find("pending");
    if (pending != nullptr)
    {
        if (!pending->IsArray())
            return std::unexpected(Error("the manifest is damaged: 'pending' is not a list", fileForErrors));
        for (const JsonValue& item : pending->Items())
        {
            const std::string raw = item.IsString() ? std::string(item.AsString()) : std::string();
            const std::optional<std::string> path = ExportPathRules::CleanRelative(raw);
            if (!path || *path != raw)
                return std::unexpected(Error(std::format("the manifest is damaged: the pending path '{}' is not a clean relative path", raw), fileForErrors));
            manifest.m_pending.insert(*path);
        }
    }
    return manifest;
}

std::expected<ExportManifest, Error> ExportManifest::Load(const std::filesystem::path& root)
{
    const std::filesystem::path file = FileFor(root);
    std::error_code ec;
    const std::filesystem::file_status status = std::filesystem::status(file, ec);
    if (ec || status.type() == std::filesystem::file_type::not_found)
        return ExportManifest();
    if (status.type() != std::filesystem::file_type::regular)
        return std::unexpected(Error("the manifest path exists and is not a file", file));
    const std::expected<std::string, Error> text = GenericData::FileUtil::ReadTextFile(file);
    if (!text)
        return std::unexpected(text.error());
    return FromText(*text, file);
}

std::string ExportManifest::ToText() const
{
    std::vector<JsonValue> files;
    files.reserve(m_files.size());
    for (const auto& [path, file] : m_files)
        files.push_back(ToJson(file));
    std::vector<JsonValue::Member> members;
    members.emplace_back("$format", JsonValue::String(std::string(FormatName)));
    members.emplace_back("$formatVersion", JsonValue::Number(static_cast<std::int64_t>(FormatVersion)));
    members.emplace_back("application", JsonValue::String("RetroManager"));
    members.emplace_back("files", JsonValue::Array(std::move(files)));
    if (!m_pending.empty())
    {
        std::vector<JsonValue> pending;
        pending.reserve(m_pending.size());
        for (const std::string& path : m_pending)
            pending.push_back(JsonValue::String(path));
        members.emplace_back("pending", JsonValue::Array(std::move(pending)));
    }
    return JsonValue::Object(std::move(members)).ToText(true) + "\n";
}

std::expected<void, Error> ExportManifest::Save(const std::filesystem::path& root) const
{
    const std::filesystem::path file = FileFor(root);
    std::error_code ec;
    std::filesystem::create_directories(file.parent_path(), ec);
    if (ec)
        return std::unexpected(Error("cannot create the manifest folder: " + ec.message(), file.parent_path()));
    return GenericData::FileUtil::WriteTextFileAtomic(file, ToText());
}

const ExportManifestFile* ExportManifest::Find(std::string_view path) const
{
    const auto it = m_files.find(path);
    return it == m_files.end() ? nullptr : &it->second;
}

void ExportManifest::Set(ExportManifestFile file)
{
    std::string key = file.path;
    m_files.insert_or_assign(std::move(key), std::move(file));
}

bool ExportManifest::Erase(std::string_view path)
{
    const auto it = m_files.find(path);
    if (it == m_files.end())
        return false;
    m_files.erase(it);
    return true;
}

void ExportManifest::Merge(const ExportManifest& other)
{
    for (const auto& [path, file] : other.m_files)
        m_files.insert_or_assign(path, file);
    m_pending.insert(other.m_pending.begin(), other.m_pending.end());
}

} // namespace RetroManager
