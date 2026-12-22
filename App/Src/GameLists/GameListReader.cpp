#include "GameLists/GameListReader.h"

#include <format>

#include "FileUtil.h"
#include "GameLists/GameListEntryReader.h"
#include "Path.h"
#include "StringUtil.h"
#include "XmlDocument.h"

namespace RetroManager
{

using GenericData::Error;
using GenericData::XmlDocument;
using GenericData::XmlNode;

namespace
{

std::expected<GameListResult, Error> Convert(const XmlDocument& document, std::string_view sourceName)
{
    const XmlNode root = document.DocumentElement();
    if (root.IsNull())
        return std::unexpected(Error("the gamelist has no root element", GenericData::Path::FromUtf8(sourceName)));
    // ES writes <gameList>; be tolerant of the case.
    if (GenericData::StringUtil::ToLowerAscii(root.Name()) != "gamelist")
        return std::unexpected(Error(std::format("the root element is <{}>, not <gameList>", root.Name()), GenericData::Path::FromUtf8(sourceName)));

    GameListResult result;
    result.list.platform = root.Child("provider").ChildText("System");
    for (const XmlNode& node : root.Children())
    {
        const std::string name = GenericData::StringUtil::ToLowerAscii(node.Name());
        if (name == "game")
            result.list.games.push_back(GameListEntryReader::Read(node, result.list.games.size(), false, result.problems));
        else if (name == "folder")
            result.list.folders.push_back(GameListEntryReader::Read(node, result.list.folders.size(), true, result.problems));
    }
    return result;
}

} // namespace

std::expected<GameListResult, Error> GameListReader::LoadText(std::string_view text, std::string_view sourceName)
{
    std::expected<XmlDocument, Error> document = XmlDocument::LoadString(text, GenericData::Path::FromUtf8(sourceName));
    if (!document)
        return std::unexpected(document.error());
    return Convert(*document, sourceName);
}

std::expected<GameListResult, Error> GameListReader::LoadBytes(std::span<const std::byte> bytes, std::string_view sourceName)
{
    return LoadText(std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()), sourceName);
}

std::expected<GameListResult, Error> GameListReader::Load(const FileSource& source, std::string_view sharePath)
{
    const std::string name = std::format("{}: {}", source.Describe(), sharePath);
    std::expected<std::vector<std::byte>, Error> bytes = source.ReadFile(sharePath, MaxFileBytes);
    if (!bytes)
        return std::unexpected(bytes.error().WithContext(std::format("reading the gamelist '{}'", name)));
    return LoadBytes(*bytes, name);
}

std::expected<GameListResult, Error> GameListReader::LoadFile(const std::filesystem::path& path)
{
    std::expected<std::string, Error> text = GenericData::FileUtil::ReadTextFile(path);
    if (!text)
        return std::unexpected(text.error());
    return LoadText(*text, GenericData::Path::ToUtf8(path));
}

} // namespace RetroManager
