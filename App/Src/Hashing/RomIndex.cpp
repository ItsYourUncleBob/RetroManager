#include "Hashing/RomIndex.h"

#include <algorithm>
#include <format>
#include <set>
#include <system_error>

#include "FileUtil.h"
#include "JsonParser.h"
#include "JsonValue.h"
#include "Log.h"
#include "Path.h"

namespace RetroManager
{

using GenericData::Error;
using GenericData::JsonValue;

namespace
{

std::string RequiredString(const JsonValue& object, const char* key, bool& ok)
{
    const JsonValue* value = object.Find(key);
    if (value == nullptr || !value->IsString())
    {
        ok = false;
        return {};
    }
    return std::string(value->AsString());
}

std::int64_t RequiredInt(const JsonValue& object, const char* key, bool& ok)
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

JsonValue ToJson(const RomIndexEntry& entry)
{
    std::vector<JsonValue::Member> members;
    members.emplace_back("path", JsonValue::String(entry.relativePath));
    members.emplace_back("size", JsonValue::Number(static_cast<std::int64_t>(entry.size)));
    members.emplace_back("time", JsonValue::Number(entry.modifiedTime));
    members.emplace_back("hashedSize", JsonValue::Number(static_cast<std::int64_t>(entry.hash.hashes.size)));
    members.emplace_back("crc32", JsonValue::String(entry.hash.hashes.crc32));
    members.emplace_back("md5", JsonValue::String(entry.hash.hashes.md5));
    members.emplace_back("sha1", JsonValue::String(entry.hash.hashes.sha1));
    members.emplace_back("hashed", JsonValue::String(entry.hash.hashed == RomHashedPart::ZipEntry ? "zipEntry" : "file"));
    if (entry.hash.hashed == RomHashedPart::ZipEntry)
        members.emplace_back("entry", JsonValue::String(entry.hash.entryName));
    return JsonValue::Object(std::move(members));
}

std::expected<RomIndexEntry, std::string> FromJson(const JsonValue& value)
{
    if (!value.IsObject())
        return std::unexpected("an entry is not an object");
    bool ok = true;
    RomIndexEntry entry;
    entry.relativePath = RequiredString(value, "path", ok);
    const std::int64_t size = RequiredInt(value, "size", ok);
    entry.modifiedTime = RequiredInt(value, "time", ok);
    const std::int64_t hashedSize = RequiredInt(value, "hashedSize", ok);
    entry.hash.hashes.crc32 = RequiredString(value, "crc32", ok);
    entry.hash.hashes.md5 = RequiredString(value, "md5", ok);
    entry.hash.hashes.sha1 = RequiredString(value, "sha1", ok);
    const std::string hashed = RequiredString(value, "hashed", ok);
    if (!ok || entry.relativePath.empty() || size < 0 || hashedSize < 0)
        return std::unexpected(std::format("the entry '{}' is incomplete or has invalid values", entry.relativePath));
    if (hashed == "zipEntry")
    {
        entry.hash.hashed = RomHashedPart::ZipEntry;
        entry.hash.entryName = RequiredString(value, "entry", ok);
        if (!ok)
            return std::unexpected(std::format("the entry '{}' has no zip entry name", entry.relativePath));
    }
    else if (hashed != "file")
        return std::unexpected(std::format("the entry '{}' has an unknown 'hashed' value", entry.relativePath));
    entry.size = static_cast<std::uint64_t>(size);
    entry.hash.fileSize = entry.size;
    entry.hash.hashes.size = static_cast<std::uint64_t>(hashedSize);
    return entry;
}

struct ByPath
{
    bool operator()(const RomIndexEntry* a, const RomIndexEntry* b) const { return a->relativePath < b->relativePath; }
};

} // namespace

std::expected<RomIndex, Error> RomIndex::FromText(std::string_view text, const std::filesystem::path& fileForErrors)
{
    const std::expected<JsonValue, Error> json = GenericData::JsonParser::Parse(text, fileForErrors);
    if (!json)
        return std::unexpected(json.error());
    if (!json->IsObject())
        return std::unexpected(Error("the index is not a JSON object", fileForErrors));
    const JsonValue* format = json->Find("$format");
    if (format == nullptr || !format->IsString() || format->AsString() != FormatName)
        return std::unexpected(Error(std::format("not a {} file", FormatName), fileForErrors));
    const JsonValue* version = json->Find("$formatVersion");
    const std::optional<std::int64_t> number = version != nullptr && version->IsNumber() ? version->ToInt64() : std::nullopt;
    if (!number || *number < 1 || *number > FormatVersion)
        return std::unexpected(Error(std::format("the index version is not supported (this reader handles version {})", FormatVersion), fileForErrors));
    const JsonValue* files = json->Find("files");
    if (files == nullptr || !files->IsArray())
        return std::unexpected(Error("the index has no 'files' list", fileForErrors));

    RomIndex index;
    for (const JsonValue& item : files->Items())
    {
        std::expected<RomIndexEntry, std::string> entry = FromJson(item);
        if (!entry)
            return std::unexpected(Error(entry.error(), fileForErrors));
        std::string key = entry->relativePath;
        index.m_entries.insert_or_assign(std::move(key), std::move(*entry));
    }
    return index;
}

std::expected<RomIndex, Error> RomIndex::Load(const std::filesystem::path& file)
{
    std::error_code code;
    if (!std::filesystem::exists(file, code))
        return RomIndex();
    const std::expected<std::string, Error> text = GenericData::FileUtil::ReadTextFile(file);
    if (!text)
        return std::unexpected(text.error());
    return FromText(*text, file);
}

RomIndex RomIndex::LoadOrEmpty(const std::filesystem::path& file, std::string& warning)
{
    warning.clear();
    std::expected<RomIndex, Error> loaded = Load(file);
    if (loaded)
        return std::move(*loaded);
    warning = std::format("The ROM index '{}' is damaged and will be ignored: {}", GenericData::Path::ToNativeUtf8(file), loaded.error().ToString());
    GenericData::Log::Warning() << warning;
    RomIndex index;
    // Replace the damaged file at the next save.
    index.m_dirty = true;
    return index;
}

const RomIndexEntry* RomIndex::Lookup(std::string_view relativePath, std::uint64_t size, std::int64_t modifiedTime) const
{
    const auto found = m_entries.find(std::string(relativePath));
    if (found == m_entries.end() || found->second.size != size || found->second.modifiedTime != modifiedTime)
        return nullptr;
    return &found->second;
}

void RomIndex::Update(RomIndexEntry entry)
{
    std::string key = entry.relativePath;
    m_entries.insert_or_assign(std::move(key), std::move(entry));
    m_dirty = true;
}

bool RomIndex::Remove(std::string_view relativePath)
{
    if (m_entries.erase(std::string(relativePath)) == 0)
        return false;
    m_dirty = true;
    return true;
}

std::size_t RomIndex::RemoveAllExcept(const std::vector<std::string>& keep)
{
    const std::set<std::string_view> wanted(keep.begin(), keep.end());
    std::size_t removed = 0;
    for (auto it = m_entries.begin(); it != m_entries.end();)
    {
        if (wanted.contains(it->first))
            ++it;
        else
        {
            it = m_entries.erase(it);
            ++removed;
        }
    }
    if (removed > 0)
        m_dirty = true;
    return removed;
}

std::vector<const RomIndexEntry*> RomIndex::SortedEntries() const
{
    std::vector<const RomIndexEntry*> result;
    result.reserve(m_entries.size());
    for (const auto& item : m_entries)
        result.push_back(&item.second);
    std::ranges::sort(result, ByPath());
    return result;
}

std::string RomIndex::ToText() const
{
    std::vector<JsonValue> items;
    items.reserve(m_entries.size());
    for (const RomIndexEntry* entry : SortedEntries())
        items.push_back(ToJson(*entry));
    std::vector<JsonValue::Member> members;
    members.emplace_back("$format", JsonValue::String(std::string(FormatName)));
    members.emplace_back("$formatVersion", JsonValue::Number(static_cast<std::int64_t>(FormatVersion)));
    members.emplace_back("files", JsonValue::Array(std::move(items)));
    return JsonValue::Object(std::move(members)).ToText(false);
}

std::expected<void, Error> RomIndex::Save(const std::filesystem::path& file)
{
    std::error_code code;
    if (file.has_parent_path())
    {
        std::filesystem::create_directories(file.parent_path(), code);
        if (code)
            return std::unexpected(Error(std::format("cannot create the folder of the ROM index: {}", code.message()), file));
    }
    if (std::expected<void, Error> written = GenericData::FileUtil::WriteTextFileAtomic(file, ToText()); !written)
        return written;
    m_dirty = false;
    return {};
}

} // namespace RetroManager
