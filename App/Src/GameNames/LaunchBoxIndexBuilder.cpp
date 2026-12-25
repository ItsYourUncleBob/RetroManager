#include "GameNames/LaunchBoxIndexBuilder.h"

#include <charconv>
#include <format>

#include "Identify/DatCharReader.h"
#include "Path.h"
#include "GameNames/LaunchBoxRecordReader.h"

namespace RetroManager
{

bool LaunchBoxIndexBuilder::HasData(const std::filesystem::path& folder)
{
    std::error_code ec;
    return std::filesystem::is_regular_file(folder / MetadataFile, ec);
}

bool LaunchBoxIndexBuilder::WantsField(std::string_view recordType, std::string_view field) const
{
    if (recordType == "Game")
        return field == "DatabaseID" || field == "Name" || field == "Platform";
    if (recordType == "GameAlternateName")
        return field == "DatabaseID" || field == "AlternateName";
    if (recordType == "File")
        return field == "FileName" || field == "Platform" || field == "GameName";
    return false;
}

void LaunchBoxIndexBuilder::OnRecord(const LaunchBoxRecord& record)
{
    if (record.type == "Game")
    {
        const std::string& idText = record.Field("DatabaseID");
        std::int32_t id = 0;
        std::from_chars(idText.data(), idText.data() + idText.size(), id);
        const std::string& name = record.Field("Name");
        const std::string& platform = record.Field("Platform");
        if (id > 0 && !name.empty() && !platform.empty())
            m_index.AddGame(id, name, platform);
    }
    else if (record.type == "GameAlternateName")
    {
        const std::string& idText = record.Field("DatabaseID");
        std::int32_t id = 0;
        std::from_chars(idText.data(), idText.data() + idText.size(), id);
        const std::string& name = record.Field("AlternateName");
        // A game may come after its alternate names: they are added at the end.
        if (id > 0 && !name.empty())
            m_aliases.push_back(PendingAlias{id, name});
    }
    else if (record.type == "File")
    {
        const std::string& file = record.Field("FileName");
        const std::string& game = record.Field("GameName");
        if (record.Field("Platform") == "Arcade" && !file.empty() && !game.empty())
            m_index.AddArcadeFile(file, game);
    }
}

std::expected<std::shared_ptr<const LaunchBoxNameIndex>, GenericData::Error> LaunchBoxIndexBuilder::Build(const std::filesystem::path& folder,
                                                                                                      const std::atomic<bool>* cancel)
{
    using GenericData::Error;
    LaunchBoxIndexBuilder builder;
    const std::filesystem::path files[] = {folder / MetadataFile, folder / FilesFile};
    for (const std::filesystem::path& file : files)
    {
        const bool required = file.filename() == MetadataFile;
        if (!required && !std::filesystem::is_regular_file(file))
            continue;
        DatCharReader input(file);
        if (!input.IsOpen())
            return std::unexpected(Error(std::format("cannot read {}", GenericData::Path::ToNativeUtf8(file))));
        const LaunchBoxReadResult result = LaunchBoxRecordReader::Read(input, builder, cancel);
        if (result.cancelled)
            return std::unexpected(Error("cancelled"));
        if (result.damaged && required)
            return std::unexpected(Error(std::format("{}: {}", GenericData::Path::ToNativeUtf8(file), result.problem)));
    }
    for (PendingAlias& alias : builder.m_aliases)
        builder.m_index.AddAlternateName(alias.id, std::move(alias.name));
    builder.m_aliases.clear();
    builder.m_index.Finish();
    return std::make_shared<const LaunchBoxNameIndex>(std::move(builder.m_index));
}

} // namespace RetroManager
