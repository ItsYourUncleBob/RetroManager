#include "Imaging/MixIndex.h"

#include "FileUtil.h"
#include "JsonParser.h"
#include "JsonValue.h"

namespace RetroManager
{

using GenericData::Error;
using GenericData::JsonValue;

MixIndex MixIndex::Load(const std::filesystem::path& file, std::string* problem)
{
    MixIndex index;
    std::error_code error;
    if (!std::filesystem::exists(file, error))
        return index;
    auto parsed = GenericData::JsonParser::ParseFile(file);
    if (!parsed)
    {
        if (problem != nullptr)
            *problem = "The index of the generated pictures cannot be read (" + std::string(parsed.error().Message()) + "): every picture counts as stale";
        return index;
    }
    const JsonValue* tags = parsed->Find("Tags");
    if (tags == nullptr || !tags->IsObject())
    {
        if (problem != nullptr)
            *problem = "The index of the generated pictures has no tags: every picture counts as stale";
        return index;
    }
    for (const auto& [key, value] : tags->Members())
        if (value.IsString())
            index.m_tags[key] = std::string(value.AsString());
    return index;
}

std::string MixIndex::Tag(const std::string& key) const
{
    const auto found = m_tags.find(key);
    return found != m_tags.end() ? found->second : std::string();
}

void MixIndex::Set(const std::string& key, const std::string& tag)
{
    auto [it, inserted] = m_tags.try_emplace(key, tag);
    if (inserted || it->second != tag)
    {
        it->second = tag;
        m_changed = true;
    }
}

void MixIndex::Erase(const std::string& key)
{
    if (m_tags.erase(key) > 0)
        m_changed = true;
}

std::expected<void, Error> MixIndex::Save(const std::filesystem::path& file)
{
    std::vector<JsonValue::Member> members;
    for (const auto& [key, tag] : m_tags)
        members.emplace_back(key, JsonValue::String(tag));
    std::vector<JsonValue::Member> top;
    top.emplace_back("Version", JsonValue::Number(static_cast<std::int64_t>(1)));
    top.emplace_back("Tags", JsonValue::Object(std::move(members)));
    std::error_code error;
    std::filesystem::create_directories(file.parent_path(), error);
    if (error)
        return std::unexpected(Error("Cannot create the folder " + file.parent_path().generic_string() + ": " + error.message()));
    auto written = GenericData::FileUtil::WriteTextFileAtomic(file, JsonValue::Object(std::move(top)).ToText(true) + "\n");
    if (!written)
        return std::unexpected(written.error());
    m_changed = false;
    return {};
}

} // namespace RetroManager
